/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "VehicleEVActor.hpp"
#include "AppMates.hpp"
#include "Blinker.hpp"
#include "CSNodeFast.hpp"
#include "CSNodeNormal.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LocalLaneRouter.hpp"
//#include "RandomNumberGenerator.hpp"
#include "RoadMap.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVEnergy.hpp"
#include "VehicleEVBodyProperty.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleGlobalRoute.hpp"
#include "VehicleLocalRoute.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "ped/VehiclePedExt.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <map>

using std::cout;
using std::cerr;
using std::endl;

//======================================================================
void VehicleEVActor::act()
{
    VehicleEV*                   ev   = static_cast<VehicleEV*>(_vehicle);
    const VehicleEVBodyProperty* body = static_cast<const VehicleEVBodyProperty*>(_body);
    // 充電中の処理
    /**
     * @todo 最終的には _onCharging を false に戻して再出発させる必要がある
     * @todo section に車を配置してよいか検討が必要
     */
    if (ev->isChargingInCS())
    {
        // swapTimeのカウントダウン
        int swapTime = ev->swapTime();
        if (swapTime >= 1)
        {
            ev->setSwapTime(swapTime -1);
            _behavior->setSleepDuration( AppMates::getTimeManager().unit());
        }
        else
        // swapTimeがゼロになったら充電
        {
            charge();
        }

        if (!ev->routingFailed())
        {
            const_cast<Lane*>(_location->lane())->registerAgentToAdd(_vehicle);
        }
        return;
    }

    if (ev->isWaiting())
    {
        _behavior->setSleepDuration( AppMates::getTimeManager().unit());
        const_cast<Lane*>(_location->lane())
            ->registerAgentToAdd(_vehicle);
        return;
    }
    
    // 充電残量が直前ステップで負になった場合
    // 充電切れとしてレーンを閉塞させるため，消去する
    /// @todo 充電切れ判定のタイミングは再考の余地あり
    if (ev->batteryRemain() <= 0)
    {
        if (auto* observation = ev->routeObservation())
        {
            observation->batteryDepleted();
        }
        const_cast<RoadMap*>(_location->roadMap())->addStrandedAgent(ev);
        return;
    }

    // ここから、Vehicleの処理と同じ
    _movesToNextLane = false;

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 加速度および速度の更新
    // Update acceleration and velocity
    _behavior->setAccel(_decision->decidedAccel());
    _renewVelocity();

    // 速度履歴の保存
    // Record velocity history
    if (AppMates::getGVManager()
            .getFlag("VEHICLE_VELOCITY_HISTORY_RECORD")
            && (AppMates::getTimeManager().step()
                - _location->startingStep())
            % (int)AppMates::getGVManager().getNumeric(
                "VEHICLE_VELOCITY_HISTORY_INTERVAL")
            == 0)
    {
        _renewVelocityHistory();
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 休止状態タイマのカウントダウン
    // Countdown timer for inactive state
    if (_behavior->sleepDuration()>0)
    {
        _behavior->addSleepDuration(-AppMates::getTimeManager().unit());
    }
    // 休止状態の開始
    // Start inactive state
    else if (_decision->shouldSleep())
    {
        _behavior->setSleepDuration(1500);
        _decision->setShouldSleep(false);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 距離の更新
    // Update distance
    /**
     * @todo 2次精度にする
     */
    double gain
        = ev->velocity() * AppMates::getTimeManager().unit();
    if (_vehicle->strictRouting() && !_canAdvance(gain))
    {
        return;
    }
    _location->setOldDistance(ev->distance());
    _location->addDistance(gain);
    _location->addDistanceFromInflowBorder(gain);
    _location->addTripLength(gain);

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // レーンへの登録
    // Registration to lane
    if (_location->distance() < _location->lane()->length())
    {
        //--------------------------------------------------------------
        /*
         * 車両がレーンの終点に達していない場合は同一レーンに登録する
         *
         * Register in the same lane if the car has not reached the end
         * of the lane.
         */
        const_cast<Lane*>(_location->lane())->putAgent(_vehicle);

        /*
         * 加えて，車両が単路部にいる場合で，次の交差点まで50m以内で，
         * 次に右左折するときはウィンカーを点ける
         *
         * Additionally, turn on the blinker if the car is on a section,
         * is within 50m to the next intersection, and will turn left or
         * right.
         */
        if (_location->section())
        {
            if (_location->section()
                    ->distanceToNext(_location->lane(),
                        _location->distance())<=50
                    && (_localRoute->turning().value()
                        != _blinker->direction()))
            {
                if (_localRoute->turning() == RD::LEFT)
                {
                    _blinker->setLeft();
                }
                else if (_localRoute->turning() == RD::RIGHT)
                {
                    _blinker->setRight();
                }
                else
                {
                    _blinker->setNone();
                }
            }
        }

        // 単路部内では5秒おきに車線変更を判断する
        // Judge lane-change in every 5 seconds in a section
        if (_location->section()
                && (!_decision->isLaneChangeExecutable()
                    && !_decision->isLaneChangeActive()))
        {
            if (((AppMates::getTimeManager().time()
                            - _location->startingTime())%5000==0)
                    && (AppMates::getTimeManager().time()
                        !=_location->startingTime()))
            {
                _requiresLocalReroute = true;
            }
        }
    }
    else
    {
        //--------------------------------------------------------------
        // 次の車線に移る
        // Move to next lane

        // 次の車線を基準にするので，oldDistanceはマイナス
        // oldDistance is negative because it is based on the next lane
        _location->addOldDistance(-(_location->lane()->length()));
        _location->addDistance(-(_location->lane()->length()));

        // VehicleLocationの_lane, _intersection, _sectionの更新
        // Update _lane, _intersection, _section of VehicleLocation
        if (!_location->section())
        {
            assert(_location->intersection());

            // 単路部内の停止回数をクリア
            // Clear the number of pausing in section
            _behavior->setNumPausing(0);

            if (_location->intersection()
                    ->containsLane(_location->nextLane()))
            {
                // 交差点内の次の車線へ
                // To the next lane in the intersection
                _runIntersection2Intersection();
            }
            else
            {
                // 交差点から単路部へ
                // From intersection to sectioS
                _location->setDistanceFromInflowBorder(0);
                _runIntersection2Section();
                if (_blinker->direction()!=Blinker::NONE)
                {
                    _blinker->setNone();
                }
            }
        }
        else
        {
            // ここまで、Vehicleの処理と同じ。
            // [EV]
            Intersection* frontIntersection = _location->section()->intersection(
                    _location->section()->isUp( _location->lane() )
                    );
            if (_location->section()
                    ->containsLane(_location->nextLane()))
            {
                // 単路部内の次の車線へ
                // To the next lane in the section
                _runSection2Section();
            }
            else
            {
                bool enterCS = false;
                if (frontIntersection == ev->targetCS())
                {
                    // A normal CS is also a destination. Recheck on arrival
                    // even when the selection strategy ignored charging time.
                    if (auto* normal = dynamic_cast<CSNodeNormal*>(frontIntersection))
                    {
                        const double seconds = normal->chargingTimeForRouting(ev);
                        enterCS = seconds > 0 && std::isfinite(seconds);
                    }
                    else
                    {
                        enterCS = typeid(*frontIntersection) == typeid(CSNodeFast);
                    }
                }
                if (enterCS)
                {
                    // 単路からCSへ
                    _runSection2CS();
                }
                else
                {
                    // 単路部から交差点へ
                    // From section to intersection
                    _location->setDistanceFromInflowBorder(0);
                    _runSection2Intersection();
                }
            }
        }

        // ここから、Vehicleの処理と同じ

        // 失敗車は次ステップの車線に登録しない。今回の走行電力は積算する。
        // Avoid a stale next-step entry but still account for this step's energy.
        if (!ev->routingFailed())
        {
            const_cast<Lane*>(_location->lane())
                ->registerAgentToAdd(_vehicle);
            const_cast<Lane*>(_location->lane())
                ->setLastArrivalTime(AppMates::getTimeManager().time());
        }
    }

#ifdef INCLUDE_PEDESTRIANS
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 上流で停止できず進入してしまう予定の横断歩道レーンへの登録
     *
     * Registration to the crosswalk lane that this vehicle will enter
     * without being able to stop upstream.
     */
    if (!ev->routingFailed() && ev->pedExt()->requiresNotification())
    {
        ev->pedExt()->notifyCrosswalkLane();
    }
#endif //INCLUDE_PEDESTRIANS

    // ここまでVehicleと同じ

    const double workJ = ev_energy::wheelWork(
        *body, _behavior->velocity(), _behavior->accel(),
        _location->lane()->gradient(), AppMates::getTimeManager().unit()).totalJ();

    // 待機列・充電中の車両はこの走行ステップを通らない。
    // Queued and charging EVs return before this driving step.
    ev->applyDrivingEnergy(workJ);

    // 電池残量は既定値内となる
    // SOCが一定値以下ならば経路探索のフラグを立てる
    if (ev->threshold() && !ev->isRunningToCharge())
    {
        ev->setRunningToCharge(true);
    }
}

//======================================================================
void VehicleEVActor::charge()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    ev->setSwapTime(0);

    Intersection* intersection = const_cast<Intersection*>(_location->intersection());
    CSNodeBase*   csNode       = dynamic_cast<CSNodeBase*>(intersection);
    if (! csNode)
    {
        return;
    }

    // 目標到達後の経路・車線処理はCSのロック外で行う。
    // Release the station lock before route and lane processing at the target SOC.
    if (csNode->applyChargingStep(ev))
    {
        const bool fast = typeid(*intersection) == typeid(CSNodeFast);
        const bool depart = fast && intersection != _globalRoute->goal();
        // 出庫不可でも給電は完了。次の待機車に充電口を渡す。
        // Release the port even if the onward trip fails.
        csNode->removeEV(ev);
        if (depart && (!_canLeaveIntersection() || !_checkDeparture(ev)))
        {
            return;
        }
        ev->setRunningToCharge(false);
        if (depart)
        {
            _location->setDistanceFromInflowBorder(0);
            VehicleActor::_runIntersection2Section(ExitKind::CS_DEPARTURE);
        }
        if (fast)
        {
            // 終点でも充電が終わった時刻を記録する。
            // Record the end of service even at the destination.
            ev->setRestartTime(AppMates::getTimeManager().time());
        }
    }
    else
    {
      _behavior->setSleepDuration(AppMates::getTimeManager().unit() * 2);
    }
}

//======================================================================
// 構内で実残量・実時刻を使う。流出先の単路はまだ全長が未走行。
// Replay while still in the station, with actual energy, time and a full first section.
bool VehicleEVActor::_checkDeparture(VehicleEV* ev)
{
    const auto* rear = _location->intersection();
    const auto* outgoing = rear->nextSection(_location->lane());
    const auto* front = outgoing->anotherIntersection(rear);
    if (ev->canKeepChargingRoute(rear, front))
    {
        return true;
    }

    // 充電済みの施設を再選択せず、残りの必須訪問を経て終点へ向かう。
    // Retry the onward leg through the remaining gates without requesting service again.
    const auto trial = ev->trialChargingRoute(rear, front, _globalRoute->goal());
    if (ev->commitChargingRoute(trial))
    {
        _requiresReroute = false;
        return true;
    }
    _failChargingPlan(ev, outgoing, trial);
    return false;
}

//======================================================================
VehicleEV::CSSearchStrategyFnPtr VehicleEVActor::_ordinary = &VehicleEV::evalByWaitingTimeSumCost;
VehicleEV::CSSearchStrategyFnPtr VehicleEVActor::_receiver = &VehicleEV::evalByWaitingTimeSumCost;

void VehicleEVActor::configureStrategy(
    bool receiver, const std::string& value, const std::string& source)
{
    static const std::map<std::string, VehicleEV::CSSearchStrategyFnPtr> strategies {
        {"RANDOM", &VehicleEV::evalByRandom},
        {"EUCLID", &VehicleEV::evalByEuclid},
        {"COST", &VehicleEV::evalByCost},
        {"SUM_COST", &VehicleEV::evalBySumCost},
        {"WAITING_SUM_COST", &VehicleEV::evalByWaitingTimeSumCost}
    };
    // 旧名は警告し、待ち予測を行わないことを明示する。
    // Retain the legacy alias but make the lack of prediction explicit.
    const bool legacy = value == "FUTURE_WAITING_SUM_COST";
    const auto it = strategies.find(legacy ? "WAITING_SUM_COST" : value);
    if (it == strategies.end())
    {
        cerr << "ERROR: " << source << "=" << value << " expected one of";
        for (const auto& strategy : strategies) cerr << " " << strategy.first;
        cerr << endl;
        std::exit(EXIT_FAILURE);
    }
    if (legacy)
    {
        cerr << "WARNING: " << source << "=" << value
             << " is not implemented, using WAITING_SUM_COST" << endl;
    }
    (receiver ? _receiver : _ordinary) = it->second;
}

//======================================================================
void VehicleEVActor::_failChargingPlan(
    VehicleEV* ev, const Section* outgoing, const VehicleEV::ChargingRouteTrial& trial)
{
    const auto* rear = _location->intersection();
    const auto* front = outgoing->anotherIntersection(rear);
    // 試算の始点には進入元がないので、実際の転向規制も確認する。
    // The trial starts at rear and cannot see the actual incoming turn.
    const auto* restriction = outgoing->entryRestriction(
        _location->prevIntersection(), rear, *_body->type());
    const char* reason = restriction ? restriction
        : trial.valid() ? "stale_charging_route" : trial.reason();
    const auto* section = restriction ? outgoing : trial.failedSection;
    const bool isolate = !ev->strictRouting() && !restriction && trial.energyOnlyFailure;
#pragma omp critical(out_critical)
    {
        cerr << (isolate ? "WARNING" : "ERROR")
             << ": no feasible charging plan: vehicle=" << ev->id()
             << " reason=" << reason << " remaining_j=" << ev->batteryRemain()
             << " section=" << (section ? section->id() : "-")
             << " time_ms=" << AppMates::getTimeManager().time() << endl;
    }
    if (isolate)
    {
        ev->retireInfeasibleTrip(rear, front, trial);
    }
    else if (restriction)
    {
        ev->stopRouting(_location->prevIntersection(), rear, front, reason);
    }
    else
    {
        ev->stopRouting(rear, nullptr, front, reason);
    }
}

//======================================================================
void VehicleEVActor::_runIntersection2Section()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    _resetPauseState();

    _location->setSection
        (_location->intersection()->nextSection(_location->lane()));

    // 交差点に通過時間を通知
    // Notify passing time to intersection
    int from
        = _location->intersection()->direction(_location->prevIntersection());
    int to = _location->intersection()->direction(_location->section());
    assert(0<=from && from<_location->intersection()->numNexts());
    assert(0<=to && to<_location->intersection()->numNexts());

    if (auto* observation = _vehicle->routeObservation())
    {
        observation->enteredSection(
            _location->prevIntersection(), _location->intersection(),
            _location->section(), *_body->type());
    }

    // リンク旅行時間の記録
    // Record link travel time
    _location->intersection()
        ->linkFlowRecord(from)
        ->recordOutflowFromIntersection(_vehicle, to);
    _location->setSectionInflowTime(AppMates::getTimeManager().time());

    // Intersection::_watchedVehiclesのリセット
    // Reset Intersection::_watchedVehicles
    if (_behavior->isNotifying())
    {
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
        const_cast<Intersection*>(_location->intersection())
            ->eraseWatchedVehicle(_vehicle);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 選択と経路の確定を、車線の更新より先に行う。
    // Commit the chosen route before the local lane update.
    const auto* rear = _location->intersection();
    const auto* front = _location->section()->anotherIntersection(rear);
    if (ev->isRunningToCharge()
        && (ev->canReceiveWaitingInfo() || !ev->targetCS()
            || !ev->canKeepChargingRoute(rear, front)))
    {
        const auto strategy = ev->canReceiveWaitingInfo() ? _receiver : _ordinary;
        const auto trial = ev->selectChargingRoute(strategy, rear, front);
        if (ev->commitChargingRoute(trial))
        {
            _requiresReroute = false;
        }
        else if (trial.valid() ? !ev->canKeepChargingRoute(rear, front) : !trial.canKeepCurrent)
        {
            _failChargingPlan(ev, _location->section(), trial);
        }
    }
    // [EV] ここまで

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 車線変更の失敗などにより、計画経路を維持できなくなる場合がある。
     * そのような状況を検出した際に、ログを出力する。
     *
     * If a lane change fails, the planned route may no longer be feasible.
     * In such cases, this block outputs logs.
     */
    if (_location->prevIntersection())
    {
        Intersection* next
            = _location->intersection()
            ->next(_location->intersection()
                   ->direction(_location->section()));
        if (dynamic_cast<ODNode*>(next)==nullptr
            && _globalRoute->next(_location->intersection(), next)
            ==nullptr)
        {
            if (AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
            {
                cout << "vehicle: " << ev->id()
                     << ", route deviation detected after passing intersection: "
                     << _location->intersection()->id() << endl;

                cout << "prev:" << _location->prevIntersection()->id()
                     << ", curr:" << _location->intersection()->id()
                     << ", next:" << next->id() << endl;
            }
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    _location->setPrevIntersection(_location->intersection());
    _location->setIntersection(nullptr);

    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());

    // postact() 内で localReroute する
    // localReroute in postact()
    _requiresLocalReroute = true;
}

//======================================================================
void VehicleEVActor::_runSection2CS()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    const CSNodeBase* cs = static_cast<const CSNodeBase*>(
            _location->section()->nextIntersection(_location->lane())
            );
    _location->setIntersection(cs);

    /*
     * 車線変更を行いながら交差点に進入する場合は強制終了
     *
     * In the case of entering an intersection while lane-changing,
     * forced to terminate it.
     */
    if (_decision->isLaneChangeActive())
    {
        if (AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
        {
            cerr << "vehicle:" << _vehicle->id()
                 << " enters intersection while lane changing"
                 << " from section:" << _location->section()->id() << endl;
        }
        const_cast<VehicleLaneChangeActor*>(_vehicle->laneChangeActor())
            ->abortLaneChange();
    }

    // リンク旅行時間の記録
    // Record link travel time
    bool isUp = _location->section()->isUp(_location->lane());
    _location->section()->linkFlowRecord(isUp)->recordOutflowFromSection(
        _vehicle);

    if (_location->section()->linkFlowMonitor(isUp))
    {
        _location->section()->linkFlowMonitor(isUp)->recordPassedVehicle(
            _vehicle);
    }

    _resetPauseState();

    // 最後に通過した交差点を登録
    // Register the last passed intersection
    if (!(_location->prevIntersection()))
    {
        _globalRoute->setLastPassedIntersectionIndex(_location->intersection());
    }
    else
    {
        _globalRoute->setLastPassedIntersectionIndex(
            _location->prevIntersection(), _location->intersection());
    }

    //==================================================

    // 上流単路の実績は記録済み。急速CSへの入庫は方向差0の通過ではない。
    // The approach is recorded above. A fast-station visit is not a U-turn.
    if (typeid(*cs) == typeid(CSNodeNormal))
    {
        // 普通CS終点の従来の到着記録を維持する。
        // Preserve the existing arrival record for a normal charging destination.
        const int from = cs->direction(_location->prevIntersection());
        const int to = cs->direction(_location->section());
        cs->linkFlowRecord(from)->recordOutflowFromIntersection(_vehicle, to);
    }

    // Section::_watchedVehicles のリセット
    // Reset Section::_watchedVehicles
    if (_behavior->isNotifying())
    {
        const_cast<Section*>(_location->section())
            ->eraseWatchedVehicle(_vehicle);
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
    }

    // 通り抜け型でないCSでは、CS内で方向転換する（Laneを変える）
    if (cs->deadend())
    {
        // 同じ進行方向でCSの次の交差点がODノードの場合
        _location->setLane(
                cs->lanesTo(_location->section())[0]
                );
    }
    else
    {
        // それ以外はそのままCS内のレーンをセット
        _location->setLane(_location->nextLane());
    }
    _location->setPrevLane(_location->lane()->previousLane(0));
    _location->setSection(nullptr);
    _requiresLocalReroute = true;

    ev->setVisitedCS(cs);
    ev->setTargetCS(nullptr);

    // CSのwaitingLineに入庫した時刻の登録
    ev->setWaitingLineEntryTime(AppMates::getTimeManager().time());

    // 充電EVの登録
    const_cast<CSNodeBase*>(cs)->addEV(ev);
    // 選択のログとは別に、待ち行列への実入庫を記録する。
    // Record actual admission separately from candidate selection.
    if (ev->isWaiting() || ev->isChargingInCS())
    {
        cout << "entered CS Veh: " << ev->id() << " CS: " << cs->id()
             << " time_ms: " << ev->waitingLineEntryTime() << endl;
    }
}

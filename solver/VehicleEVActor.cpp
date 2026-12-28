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

VehicleEVActor::VehicleEVActor()
    : _recordsEnergy(AppMates::getGVManager().getFlag("FLAG_OUTPUT_EV_LINK_ENERGY")
                     || AppMates::getGVManager().getFlag("FLAG_USE_EV_LINK_ENERGY"))
{
}

//======================================================================
void VehicleEVActor::act()
{
    // 待機・給電などで走行しないステップも前回の通過を引き継がない。
    // Start a fresh interval even on waiting and charging steps.
    _beginMotionStep();
    VehicleEV*                   ev   = static_cast<VehicleEV*>(_vehicle);
    ev->beginEnergyStep();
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
    
    // 待機・充電中を除き、並列処理の終了後に電欠車を取り除く。
    // Waiting and charging EVs return above. Retire depleted EVs after parallel actions.
    if (ev->batteryRemain() <= 0)
    {
        const_cast<RoadMap*>(_location->roadMap())->addStrandedAgent(ev);
        return;
    }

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
    _location->addDistance(gain);
    _location->addDistanceFromInflowBorder(gain);
    _location->addTripLength(gain);

    // 境界を越えるステップは開始時にいた側へ全量を割り当てる。
    // A boundary step belongs entirely to the leg occupied at the start.
    const auto* section = _location->section();
    const auto* junction = _location->intersection();
    const auto* previous = _location->prevIntersection();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // レーンへの登録
    // Registration to lane
    const bool reachedLaneEnd = _location->distance() >= _location->lane()->length();
    bool enterCS = false;
    if (!reachedLaneEnd)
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

    }
    else
    {
        //--------------------------------------------------------------
        // 次の車線に移る
        // Move to next lane
        _crossLaneEnd();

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
                if (frontIntersection == ev->targetCS() && !ev->skipsChargingAdmission())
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
                // 経路の差し替え前に、実際に到達した施設だけを記録する。
                // Record physical arrivals before any route replacement, including CS departures.
                if (frontIntersection && typeid(*frontIntersection) == typeid(CSNodeFast))
                {
                    ev->recordFastStationArrival(frontIntersection);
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
    }

    const double workJ = ev_energy::wheelWork(
        *body, _behavior->velocity(), _behavior->accel(),
        _location->lane()->gradient(), AppMates::getTimeManager().unit()).totalJ();

    // 待機列・充電中の車両はこの走行ステップを通らない。
    // Queued and charging EVs return before this driving step.
    ev->applyDrivingEnergy(workJ);

    if (_recordsEnergy)
    {
        const auto step = ev->stepEnergy();
        _leg.propulsionJ += step.drive.propulsionJ;
        _leg.auxiliaryJ += step.drive.auxiliaryJ;
        _leg.acceptedRegenJ += step.acceptedRegenJ();
        _leg.unmetJ += step.change.unmetJ;
        _leg.netJ += step.netRoadJ();

        if (section && _location->intersection())
        {
            // CS入庫と終点到着も単路の完走。入庫自体は交差点通過ではない。
            // Station entry and arrival complete the section, never a turn.
            const auto* end = _location->intersection();
            end->linkFlowRecord(end->direction(section))
                ->completeEnergyLeg(*body->type(), EVLinkEnergy::SectionKey, _leg);
            _leg = {};
        }
        else if (junction && _location->section())
        {
            junction->linkFlowRecord(junction->direction(previous))
                ->completeEnergyLeg(*body->type(), junction->direction(_location->section()), _leg);
            _leg = {};
        }
    }

    // 到着時の電池残量と上流単路の実績を確定してから、入庫と即時出発を判定する。
    // Commit arrival energy and the approach leg before admission or immediate departure.
    if (enterCS)
    {
        _finishCSArrival(ev);
    }

    // 失敗車を除き、入庫・出発後の車線に一度だけ登録する。
    // Register only the final lane after admission or departure, unless routing failed.
    if (reachedLaneEnd && !ev->routingFailed())
    {
        const_cast<Lane*>(_location->lane())->registerAgentToAdd(_vehicle);
        const_cast<Lane*>(_location->lane())
            ->setLastArrivalTime(AppMates::getTimeManager().time());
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

    _requestPeriodicLocalReroute();

    // 閾値未満で要求し、後続の判断地点で評価する。同値は含めない。
    // Request below the configured trigger. Evaluation waits for a decision point.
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
        ev->finishCharging(AppMates::getTimeManager().time());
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
            // 出庫先で引き継いだ端数距離は出庫時に一度だけ計上する。
            // Count the carried distance on the outgoing lane once, at departure.
            _location->setOldDistance(0);
            _location->setDistanceFromInflowBorder(0);
            VehicleActor::_runIntersection2Section(ExitKind::CS_DEPARTURE);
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
void VehicleEVActor::_reportChargingFailure(
    const VehicleEV* ev, const char* reason, const Section* section, bool isolate)
{
#pragma omp critical(out_critical)
    {
        cerr << (isolate ? "WARNING" : "ERROR")
             << ": no feasible charging plan: vehicle=" << ev->id()
             << " reason=" << reason << " remaining_j=" << ev->batteryRemain()
             << " section=" << (section ? section->id() : "-")
             << " time_ms=" << AppMates::getTimeManager().time()
             << " reserve_j=" << ev->routingReserveJ() << endl;
    }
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
    _reportChargingFailure(ev, reason, section, isolate);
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
    if (ev->chargingDecisionDue(rear, front))
    {
        const auto strategy = ev->canReceiveWaitingInfo() ? _receiver : _ordinary;
        // 逸脱だけで充電先を捨てず、実際の流出先から到達可能か試算する。
        // On a deviation, try to retain the stop from the actual exit.
        // A failed trial leaves the live gates and charging plan untouched.
        VehicleEV::ChargingRouteTrial trial;
        if (ev->targetCS() && _deviatedOnExit()
            && !AppMates::getGVManager().getFlag("FLAG_COMPARE_CHARGING_ACTIONS"))
        {
            trial = ev->trialChargingRoute(rear, front, ev->targetCS());
        }
        if (!trial.valid())
        {
            trial = ev->selectChargingRoute(strategy, rear, front);
        }
        const bool pending = ev->hasDeferredCharging();
        if (ev->acceptChargingDecision(trial))
        {
            _requiresReroute = false;
        }
        else if (pending || (trial.valid() ? !ev->canKeepChargingRoute(rear, front)
                                            : !trial.canKeepCurrent))
        {
            _failChargingPlan(ev, _location->section(), trial);
        }
    }
    // [EV] ここまで

    _finishIntersectionExit();
}

//======================================================================
void VehicleEVActor::_runSection2CS()
{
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
}

//======================================================================
void VehicleEVActor::_finishCSArrival(VehicleEV* ev)
{
    const auto* cs = static_cast<const CSNodeBase*>(_location->intersection());

    // 充電EVの登録
    const_cast<CSNodeBase*>(cs)->addEV(ev);
    const bool skipped = ev->chargingQuantity().enabled && !ev->isWaiting();
    ev->setTargetCS(nullptr);
    if (skipped)
    {
        // 満充電・到着時の休止は入庫に数えず、実残量で出発可否を再検査する。
        // No admission on a met target or outage. Recheck actual energy before leaving.
        ev->setRunningToCharge(false);
        if (_canLeaveIntersection() && _checkDeparture(ev))
        {
            _location->setOldDistance(0);
            _location->setDistanceFromInflowBorder(0);
            VehicleActor::_runIntersection2Section(ExitKind::CS_DEPARTURE);
        }
        return;
    }
    // 選択のログとは別に、待ち行列への実入庫を記録する。
    // Record actual admission separately from candidate selection.
    if (ev->isWaiting() || ev->isChargingInCS())
    {
        cout << "entered CS Veh: " << ev->id() << " CS: " << cs->id()
             << " time_ms: " << ev->waitingLineEntryTime() << endl;
    }
}

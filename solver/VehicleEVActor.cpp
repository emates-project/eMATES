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
    auto* ev = static_cast<VehicleEV*>(_vehicle);
    ev->beginEnergyStep();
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

    _driveStep();
}

//======================================================================
bool VehicleEVActor::_runSection2Intersection()
{
    auto* ev = static_cast<VehicleEV*>(_vehicle);
    const auto* frontIntersection = _location->section()->nextIntersection(_location->lane());
    bool enterCS = false;
    if (frontIntersection == ev->targetCS() && !ev->skipsChargingAdmission())
    {
        // A normal CS is also a destination. Recheck on arrival
        // even when the selection strategy ignored charging time.
        if (auto* normal = dynamic_cast<const CSNodeNormal*>(frontIntersection))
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
    // 充電の候補なら移動を保留。到着残量を確定した後に空き枠を取得する。
    // Delay the station transition until arrival energy and admission are known.
    return enterCS || VehicleActor::_runSection2Intersection();
}

//======================================================================
bool VehicleEVActor::_updateLane()
{
    auto* ev = static_cast<VehicleEV*>(_vehicle);
    const auto* body = static_cast<const VehicleEVBodyProperty*>(_body);
    const auto* section = _location->section();
    const auto* junction = _location->intersection();
    const auto* previous = _location->prevIntersection();
    const bool first = !_crossedLane;
    bool enterCS = VehicleActor::_updateLane();
    const auto* cs = enterCS ? static_cast<const CSNodeBase*>(
        section->nextIntersection(_location->lane())) : nullptr;
    const auto* arrivalLane = !cs ? _location->lane()
        : cs->deadend() ? cs->lanesTo(section)[0] : _location->nextLane();

    // 境界数によらず走行電力量は一度だけ計算し、開始時の区間へ割り当てる。
    // Apply driving work once using the first transition's grade, as for
    // a single crossing. Only the leg containing that sample can close.
    if (first)
    {
        const double workJ = ev_energy::wheelWork(
            *body, _behavior->velocity(), _behavior->accel(),
            arrivalLane->gradient(), AppMates::getTimeManager().unit()).totalJ();
        ev->applyDrivingEnergy(workJ);
        if (_recordsEnergy)
        {
            _hasLegSample = true;
            const auto step = ev->stepEnergy();
            _leg.propulsionJ += step.drive.propulsionJ;
            _leg.auxiliaryJ += step.drive.auxiliaryJ;
            _leg.acceptedRegenJ += step.acceptedRegenJ();
            _leg.unmetJ += step.change.unmetJ;
            _leg.netJ += step.netRoadJ();
        }
    }
    if (cs)
    {
        using Admission = CSNodeBase::Admission;
        const auto result = const_cast<CSNodeBase*>(cs)->addEV(ev);
        if (result == Admission::Invalid)
        {
            ev->stopRouting(previous, cs, nullptr, "invalid_cs_admission");
            return false;
        }
        if (result == Admission::Full)
        {
            if (auto* m = _scene->motion()) m->admissionRefused = true;
            // 拒否車は道路上に残す。行止まりでは進入元への折返しだけを使う。
            // Keep the EV on road. At a dead end use only the return lane.
            enterCS = false;
            ev->setTargetCS(nullptr);
            if (cs == _globalRoute->goal())
                VehicleActor::_runSection2Intersection();
            else if (cs->deadend())
            {
                _runSection2CS(arrivalLane);
                _location->setNextLane(arrivalLane->nextStraightLane());
            }
            else if (cs->allowsPassage())
                VehicleActor::_runSection2Intersection();

            ev->recoverAdmission(cs, ev->canReceiveWaitingInfo() ? _receiver : _ordinary);
            if (!ev->routingFailed() && cs != _globalRoute->goal())
            {
                _requiresReroute = false;
                _plannedOnEntry = true;
            }
        }
        else
        {
            _runSection2CS(arrivalLane);
        }
    }

    // 同じステップ内で通り抜けた区間は未観測。実測の正味 0 J とは区別する。
    // A leg entered and exited in this tick has no sample, unlike measured 0 J.
    if (_hasLegSample)
    {
        if (section && _location->intersection())
        {
            // CS入庫と終点到着も単路の完走。入庫自体は交差点通過ではない。
            // Station entry and arrival complete the section, never a turn.
            const auto* end = _location->intersection();
            end->linkFlowRecord(end->direction(section))
                ->completeEnergyLeg(*body->type(), EVLinkEnergy::SectionKey, _leg);
            _leg = {};
            _hasLegSample = false;
        }
        else if (junction && _location->section())
        {
            junction->linkFlowRecord(junction->direction(previous))
                ->completeEnergyLeg(*body->type(), junction->direction(_location->section()), _leg);
            _leg = {};
            _hasLegSample = false;
        }
    }

    // 上流単路の実績を確定してから即時出発を判定する。
    // Complete the approach leg before considering an immediate departure.
    if (enterCS)
    {
        _finishCSArrival(ev);
    }

    // このステップ中に次の交差点流出に達しても初回の判断を逃さない。
    // A second crossing in this step may already be the next decision point.
    if (first && ev->threshold() && !ev->isRunningToCharge())
    {
        ev->setRunningToCharge(true);
    }
    return enterCS;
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
void VehicleEVActor::reportChargingFailure(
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
    reportChargingFailure(ev, reason, section, isolate);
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
    _location->beginSection(AppMates::getTimeManager().time());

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
    // 入庫拒否時にこの流出先で確定済みなら同じ地点で再抽選しない。
    // A refusal already triggered a decision for this exit. Do not draw twice.
    if (_plannedOnEntry)
        _plannedOnEntry = false;
    else if (ev->chargingDecisionDue(rear, front))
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
void VehicleEVActor::_runSection2CS(const Lane* arrivalLane)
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

    _location->setLane(arrivalLane);
    _location->setPrevLane(_location->lane()->previousLane(0));
    _location->setSection(nullptr);
    _requiresLocalReroute = true;
}

//======================================================================
void VehicleEVActor::_finishCSArrival(VehicleEV* ev)
{
    const auto* cs = static_cast<const CSNodeBase*>(_location->intersection());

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

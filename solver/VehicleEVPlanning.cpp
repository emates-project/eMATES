/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "VehicleEVActor.hpp"
#include "AppMates.hpp"
#include "CSNodeFast.hpp"
#include "GVManager.hpp"
#include "TimeManager.hpp"
#include "VehicleGlobalRoute.hpp"
#include <iostream>

// 配置後の発地と最初の単路を使う。走行中の交差点を仮定しない。
// Use the actual departure approach after insertion, before choosing a lane.
void VehicleEVActor::planDeparture(
    VehicleEV* ev, const Intersection* rear, const Intersection* front)
{
    if (ev->routingFailed()) return;
    ev->setRunningToCharge(true);
    if (!ev->chargingDecisionDue(rear, front)) return;
    const auto trial = ev->selectChargingRoute(
        ev->canReceiveWaitingInfo() ? _receiver : _ordinary, rear, front);
    if (ev->acceptChargingDecision(trial)) return;

    // 既存の電欠隔離と厳格時の停止条件を使い分ける。
    // Preserve the distinction between energy-only isolation and a routing error.
    const bool isolate = !ev->strictRouting() && trial.energyOnlyFailure;
    const char* reason = trial.valid() ? "stale_charging_route" : trial.reason();
    _reportChargingFailure(ev, reason, trial.failedSection, isolate);
    if (isolate)
    {
        ev->retireInfeasibleTrip(rear, front, trial);
    }
    else
    {
        ev->stopRouting(rear, nullptr, front, reason);
    }
}

bool VehicleEV::acceptChargingDecision(const ChargingRouteTrial& trial)
{
    const auto& gv = AppMates::getGVManager();
    if (!gv.getFlag("FLAG_PROACTIVE_CHARGING")) return commitChargingRoute(trial);
    const auto now = AppMates::getTimeManager().time();
    const auto limit = static_cast<ulint>(gv.getNumeric("CS_DEFER_MAX_MS"));
    const int first = _globalRoute.lastPassedIntersectionIndex();

    // 選ばれた実行可能な継続案を保留に読み替える。同じ案を二重に抽選しない。
    // Interpret a feasible future option as deferral, never as a second choice.
    if (!_deferred && !targetCS() && trial.valid() && trial.energyChecked
        && trial.visit.approach && trial.target != _globalRoute.goal()
        && dynamic_cast<const CSNodeFast*>(trial.target) && limit && first >= 0)
    {
        const auto points = "," + gv.getString("CS_DEFER_POINTS") + ",";
        const auto& live = _globalRoute.route().intersections();
        const auto& path = trial.route.intersections();
        // 次の判断地点まで現在の進路のまま進める場合だけ先送りする。
        // The current path must already take the EV to the next safe turn.
        for (std::size_t i = 0; i < path.size() && first + i < live.size(); ++i)
        {
            if (path[i] != live[first + i] || path[i] == trial.target) break;
            if (i < 2 || points.find("," + path[i]->id() + ",") == std::string::npos)
                continue;
            const auto due = std::uint64_t(now) + limit;
            _deferred.reset(new Deferred {trial, path[i], due, first});
            if (gv.getFlag("FLAG_VERBOSE"))
            {
                std::cout << "CS plan veh " << id() << " state=deferred decision_ms=" << now
                          << " next=" << path[i]->id() << " deadline_ms=" << due
                          << " continuation=" << trial.target->id()
                          << " cost=" << trial.decisionCost
                          << " arrival_j=" << trial.visit.arrivalJ << std::endl;
            }
            return true;
        }
    }

    const bool committed = commitChargingRoute(trial);
    if (!committed) _deferred.reset();
    if (gv.getFlag("FLAG_VERBOSE"))
    {
        std::cout << "CS plan veh " << id() << " state="
                  << (committed ? "committed" : "failed") << " decision_ms=" << now
                  << " target=" << (trial.target ? trial.target->id() : "-")
                  << " reason=" << (trial.valid() && !committed
                                         ? "stale_charging_route" : trial.reason());
        if (committed) std::cout << " commit_ms=" << now << " cost=" << trial.decisionCost;
        std::cout << std::endl;
    }
    return committed;
}

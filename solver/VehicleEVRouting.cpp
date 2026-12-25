/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "VehicleEV.hpp"
#include "VehicleEVEnergy.hpp"
#include "AppMates.hpp"
#include "CSNodeBase.hpp"
#include "GVManager.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include <AmuLineSegment.hpp>
#include <algorithm>
#include <cmath>

const char* VehicleEV::ChargingRouteTrial::reason() const
{
    switch (status)
    {
    case Status::Valid:             return "feasible";
    case Status::NoRoute:           return "no_route";
    case Status::InvalidInput:      return "invalid_input";
    case Status::BatteryInfeasible: return "battery_infeasible";
    case Status::MissingForecast:   return "missing_forecast";
    case Status::Unavailable:       return "unavailable";
    }
    return "invalid_input";
}

// 試算中は車両・経路・施設の状態を変更しない。キャッシュにも判定結果を保存しない。
// Forecast only. Never mutate the EV, route or station, or cache a battery verdict.
VehicleEV::ChargingRouteTrial::Status VehicleEV::_checkRouteEnergy(
    const Route& route, std::size_t first, const Intersection* target,
    const std::vector<const Intersection*>& gates, const Section*& failedSection) const
{
    using Status = ChargingRouteTrial::Status;
    const auto& path = route.intersections();
    const auto& body = *static_cast<const VehicleEVBodyProperty*>(_body.get());
    const double capacity = body.batteryCapacityWs();
    const double reserve = AppMates::getGVManager().getNumeric("EV_ROUTING_RESERVE_SOC");
    failedSection = path[first]->nextSection(path[first + 1]);
    if (!std::isfinite(capacity) || capacity <= 0 || !std::isfinite(_batteryRemain)
        || !std::isfinite(body.mechanicalLoss()) || body.mechanicalLoss() <= 0)
    {
        return Status::MissingForecast;
    }
    ev_energy::RouteBudget budget {_batteryRemain, capacity, body.energyAtSOC(reserve)};
    double timeMs = AppMates::getTimeManager().time();
    const auto* station = dynamic_cast<const CSNodeBase*>(target);
    if (station && (station->capacity() <= 0 || !std::isfinite(station->outPower())
                    || station->outPower() <= 0))
    {
        failedSection = nullptr;
        return Status::Unavailable;
    }
    const auto service = station && target != path.back()
        ? std::find(gates.begin(), gates.end(), target) : gates.end();
    auto next = gates.begin();
    for (std::size_t i = first + 1; i < path.size(); ++i)
    {
        const auto* from = path[i - 1];
        const auto* to = path[i];
        const auto* section = from->nextSection(to);
        failedSection = section;
        if (!section)
        {
            return Status::NoRoute;
        }
        const bool up = section->isUp(from, to);
        const double limit = section->speedLimitAt(up, timeMs) / 3600.0; // m/ms
        const double length = section->length();
        const double travelled = i == first + 1 && section == _location.section()
            ? _location.distanceFromInflowBorder() : 0;
        const double metres = std::max(0.0, length - std::max(0.0, travelled));
        const auto* record = section->linkFlowRecord(up);
        const double observedMs = record ? record->estimatedTravelTimeInSection() : 0;
        if (!std::isfinite(limit) || limit <= 0 || !std::isfinite(length) || length <= 0
            || !std::isfinite(travelled) || !std::isfinite(observedMs) || observedMs < 0)
        {
            return Status::MissingForecast;
        }

        // 単路実績がなければ制限速度を使う。等速時の回生率は走行モデルと同じく0。
        // Use the last completed travel-time estimate or free flow. At steady
        // speed the driving model gives no regenerative credit on a descent.
        const double speed = observedMs > 0 ? std::min(limit, length / observedMs) : limit;
        const double grade = amu::geometry::AmuLineSegment(from->center(), to->center()).gradient();
        const double travelMs = metres / speed;
        const double useJ = ev_energy::cruiseDemandJ(
            body, speed, grade, travelMs, accessoryPowerW());
        if (!std::isfinite(useJ))
        {
            return Status::MissingForecast;
        }
        if (!budget.consume(useJ))
        {
            return Status::BatteryInfeasible;
        }
        timeMs += travelMs;

        // 指定の訪問まで到達できて初めて充電する。通過と終点で後続の電力を足さない。
        // Only the designated visit supplies onward energy, after reaching it.
        if (next != gates.end() && *next == to)
        {
            if (next == service)
            {
                const double targetJ = body.energyAtSOC(0.8);
                const double seconds = CSNodeBase::chargingDurationSeconds(
                    capacity, budget.remainingJ, targetJ, station->outPower());
                const double wait = station->estimatedWaitingTime();
                if (!std::isfinite(seconds) || !std::isfinite(wait) || wait < 0)
                {
                    return Status::MissingForecast;
                }
                timeMs += (seconds + wait) * 1000.0;
                budget.remainingJ = std::max(budget.remainingJ, targetJ);
            }
            ++next;
        }

        // 単路長に含まれない交差点内を一度だけ加える。終点には流出がない。
        // Cross the junction once, separately from the graded section. No exit at the goal.
        if (i + 1 < path.size())
        {
            const int in = to->direction(from);
            const int out = to->direction(path[i + 1]);
            if (in < 0 || out < 0)
            {
                return Status::NoRoute;
            }
            const double crossingMs = to->length(in, out) / speed;
            const double crossingJ = ev_energy::cruiseDemandJ(
                body, speed, 0, crossingMs, accessoryPowerW());
            if (!std::isfinite(crossingJ))
            {
                return Status::MissingForecast;
            }
            if (!budget.consume(crossingJ))
            {
                return Status::BatteryInfeasible;
            }
            timeMs += crossingMs;
        }
    }
    failedSection = nullptr;
    return Status::Valid;
}

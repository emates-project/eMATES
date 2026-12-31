/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#include "EVExternalCS.hpp"
#include "EVChargingCurve.hpp"
#include "ODNode.hpp"
#include "RoadMap.hpp"
#include "VehicleEVEnergy.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#include <sstream>

namespace ev_external
{
    namespace
    {
        constexpr double J_PER_KWH = 3600000.0;

        bool drive(const std::vector<Leg>& legs, ev_energy::RouteBudget& budget, Plan& plan)
        {
            for (const auto& leg : legs)
            {
                if (!budget.consume(leg.demandJ)) return false;
                plan.distanceM += leg.distanceM;
                plan.travelSeconds += leg.seconds;
            }
            return true;
        }
    }

    const char* Plan::reason() const
    {
        switch (status)
        {
        case Status::Valid: return station.empty() ? "no_charge" : "external_charge";
        case Status::Closed: return "closed";
        case Status::Denied: return "access_denied";
        case Status::StationUnreachable: return "station_unreachable";
        case Status::EndpointUnreachable: return "endpoint_unreachable";
        case Status::Capacity: return "insufficient_capacity";
        case Status::InsufficientDwell: return "insufficient_dwell";
        case Status::NoChargeNeeded: return "no_charge_needed";
        default: return "invalid_energy";
        }
    }

    bool Options::feasible() const
    {
        return std::any_of(plans.begin(), plans.end(), [](const Plan& p) { return p.feasible(); });
    }

    const char* Options::reason() const
    {
        if (!boundary) return "not_applicable";
        if (!configured) return "missing_profile";
        return feasible() ? "feasible" : "no_continuation";
    }

    Plan evaluate(const Profile& p, ev_energy::RouteBudget budget,
                  const ev_energy::ChargingCurve* curve)
    {
        using Status = Plan::Status;
        Plan plan;
        plan.station = p.station;
        plan.terminalTargetJ = std::max(budget.reserveJ, p.terminalTargetJ);
        const auto reject = [&](Status status) {
            plan.status = status;
            return plan;
        };
        if (!std::isfinite(budget.remainingJ) || !std::isfinite(budget.capacityJ)
            || !std::isfinite(budget.reserveJ) || budget.reserveJ < 0
            || budget.remainingJ > budget.capacityJ || !budget.consume(0)) return plan;
        if (p.access == Profile::Access::Closed) return reject(Status::Closed);
        if (p.access == Profile::Access::Denied) return reject(Status::Denied);

        const bool stop = !p.station.empty();
        if (!drive(p.before, budget, plan))
        {
            return reject(stop ? Status::StationUnreachable : Status::EndpointUnreachable);
        }
        plan.arrivalJ = budget.remainingJ;
        if (stop)
        {
            // 終点の目標から逆算し、途中での予備量割れを防ぐ。後続の回生を先取りしない。
            // Work backwards from the target, preserving reserve at every intermediate leg.
            double required = plan.terminalTargetJ;
            if (required > budget.capacityJ) return reject(Status::Capacity);
            for (auto leg = p.after.rbegin(); leg != p.after.rend(); ++leg)
            {
                required = std::max(budget.reserveJ, required + leg->demandJ);
                if (required > budget.capacityJ) return reject(Status::Capacity);
            }
            if (required <= budget.remainingJ) return reject(Status::NoChargeNeeded);
            if (!(p.powerKW > 0)) return plan;
            plan.chargeJ = required - budget.remainingJ;
            plan.waitSeconds = p.waitSeconds;
            plan.serviceSeconds = ev_energy::acceptance(curve).integrate(
                budget.capacityJ, budget.remainingJ, required, p.powerKW).seconds;
            if (plan.waitSeconds + plan.serviceSeconds > p.dwellSeconds)
                return reject(Status::InsufficientDwell);
            plan.costYen = plan.chargeJ / J_PER_KWH * p.pricePerKWh;
            budget.remainingJ = required;
        }

        if (!drive(p.after, budget, plan)) return reject(Status::EndpointUnreachable);
        if (!std::isfinite(plan.travelSeconds) || !std::isfinite(plan.distanceM)
            || !std::isfinite(plan.costYen)) return plan;
        plan.finalJ = budget.remainingJ;
        plan.shortfallJ = std::max(0.0, plan.terminalTargetJ - plan.finalJ);
        plan.status = Status::Valid;
        return plan;
    }

    Options Profiles::forecast(const std::string& exit, const std::string& approach,
                               double timeMs, const ev_energy::RouteBudget& budget,
                               const ev_energy::ChargingCurve* curve) const
    {
        Options result;
        const auto group = _profiles.find(exit);
        if (group == _profiles.end()) return result;
        result.boundary = true;
        for (const auto& row : group->second)
        {
            if (row.approach != approach || row.purpose != _purpose
                || !(row.beginMs <= timeMs && timeMs < row.endMs)) continue;
            result.configured = true;
            result.plans.push_back(evaluate(row, budget, curve));
        }
        return result;
    }

    namespace
    {
        std::vector<std::string> split(const std::string& input, char delimiter)
        {
            std::vector<std::string> parts;
            std::istringstream stream(input);
            std::string field;
            while (std::getline(stream, field, delimiter))
            {
                const auto start = field.find_first_not_of(" \t\r");
                const auto end = field.find_last_not_of(" \t\r");
                parts.push_back(start == std::string::npos ? "" : field.substr(start, end - start + 1));
            }
            if (!input.empty() && input.back() == delimiter) parts.emplace_back();
            return parts;
        }

        bool number(const std::string& field, double& value)
        {
            std::istringstream input(field);
            return (input >> value) && (input >> std::ws).eof() && std::isfinite(value);
        }

        bool node(std::string& id)
        {
            if (id.empty() || id.size() > NUM_FIGURE_FOR_INTERSECTION
                || id.find_first_not_of("0123456789") != std::string::npos) return false;
            id.insert(0, NUM_FIGURE_FOR_INTERSECTION - id.size(), '0');
            return true;
        }

        bool label(const std::string& id)
        {
            return !id.empty() && id.find_first_not_of(
                "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == std::string::npos;
        }

        bool legs(const std::string& field, std::vector<Leg>& result)
        {
            for (const auto& segment : split(field, '|'))
            {
                const auto parts = split(segment, ':');
                Leg leg;
                if (parts.size() != 3 || !number(parts[0], leg.distanceM) || leg.distanceM < 0
                    || !number(parts[1], leg.seconds) || leg.seconds < 0
                    || !number(parts[2], leg.demandJ)) return false;
                leg.demandJ *= J_PER_KWH;
                if (!std::isfinite(leg.demandJ)) return false;
                result.push_back(leg);
            }
            return !result.empty();
        }
    }

    bool Profiles::load(const RoadMap& road, const std::string& path, const std::string& purpose)
    {
        std::ifstream input(path);
        std::size_t lineNo = 0;
        const auto fail = [&](const char* message) {
            std::cerr << "ERROR: " << path << ':' << lineNo << ": " << message << '\n';
            return false;
        };
        if (!input) return fail("cannot open EV_EXTERNAL_CS_FILE");
        if (!label(purpose)) return fail("invalid EV_EXTERNAL_CS_PURPOSE");
        Profiles parsed;
        parsed._purpose = purpose;
        std::string line;
        while (std::getline(input, line))
        {
            ++lineNo;
            line = line.substr(0, line.find('#'));
            if (line.find_first_not_of(" \t\r") == std::string::npos) continue;
            auto fields = split(line, ',');
            if (fields.size() != 14 || !node(fields[0]) || !node(fields[1])
                || !label(fields[2]) || !label(fields[5]))
                return fail("expected 14 fields with valid IDs, purpose and station");
            const auto* end = dynamic_cast<const ODNode*>(road.intersection(fields[0]));
            const auto* approach = road.intersection(fields[1]);
            if (!end || !approach || end->direction(approach) < 0)
                return fail("expected a boundary OD and its upstream node");
            Profile p;
            p.approach = fields[1];
            p.purpose = fields[2];
            if (fields[5] != "NONE") p.station = fields[5];
            if (fields[6] == "CLOSED") p.access = Profile::Access::Closed;
            else if (fields[6] == "DENIED") p.access = Profile::Access::Denied;
            else if (fields[6] != "OPEN") return fail("expected OPEN, CLOSED or DENIED");
            if (!number(fields[3], p.beginMs) || p.beginMs < 0
                || !number(fields[4], p.endMs) || p.beginMs >= p.endMs
                || !number(fields[7], p.powerKW) || p.powerKW < 0
                || !number(fields[8], p.pricePerKWh) || p.pricePerKWh < 0
                || !number(fields[9], p.waitSeconds) || p.waitSeconds < 0
                || !number(fields[10], p.dwellSeconds) || p.dwellSeconds < 0
                || !number(fields[11], p.terminalTargetJ) || p.terminalTargetJ < 0
                || !legs(fields[12], p.before) || !legs(fields[13], p.after))
                return fail("invalid window, station parameters, terminal energy or road legs");
            p.terminalTargetJ *= J_PER_KWH;
            if (!std::isfinite(p.terminalTargetJ) || !std::isfinite(1000 * p.powerKW)
                || (p.station.empty() && (p.access != Profile::Access::Open || p.powerKW
                    || p.pricePerKWh || p.waitSeconds || p.dwellSeconds))
                || (!p.station.empty() && p.access == Profile::Access::Open && p.powerKW == 0))
                return fail("invalid charging parameters for OPEN or NONE");
            auto& group = parsed._profiles[fields[0]];
            for (const auto& row : group)
            {
                if (row.approach == p.approach && row.purpose == p.purpose
                    && row.beginMs < p.endMs && p.beginMs < row.endMs
                    && (row.station == p.station || row.terminalTargetJ != p.terminalTargetJ))
                    return fail("duplicate option or conflicting terminal target in overlapping windows");
            }
            group.push_back(std::move(p));
        }
        if (!input.eof() || parsed.empty()) return fail("unreadable or empty external profiles");
        *this = std::move(parsed);
        return true;
    }
}

/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#pragma once

#include <map>
#include <string>
#include <vector>

class RoadMap;
namespace ev_energy { struct RouteBudget; struct ChargingCurve; }

// 道路網の外の旅程。実際の施設・充電・経由地は変更しない。
// Beyond-boundary forecasts never alter a real station, battery or waypoint.
namespace ev_external
{
    struct Leg
    {
        double distanceM;
        double seconds;
        double demandJ;
    };

    struct Profile
    {
        std::string approach, purpose, station; // Empty station is an explicit no-charge option.
        double beginMs = 0, endMs = 0;
        enum class Access { Open, Closed, Denied };
        Access access = Access::Open;
        std::vector<Leg> before, after;
        double powerKW = 0, pricePerKWh = 0, waitSeconds = 0, dwellSeconds = 0;
        double terminalTargetJ = 0;
    };

    struct Plan
    {
        enum class Status
        {
            Valid, Closed, Denied, InvalidEnergy, StationUnreachable,
            Capacity, InsufficientDwell, EndpointUnreachable, NoChargeNeeded
        };
        Status status = Status::InvalidEnergy;
        std::string station;
        double arrivalJ = 0, finalJ = 0;
        double chargeJ = 0, terminalTargetJ = 0, shortfallJ = 0;
        double distanceM = 0, travelSeconds = 0, waitSeconds = 0, serviceSeconds = 0;
        double costYen = 0; // Electricity only, excluding value of time.
        bool feasible() const { return status == Status::Valid; }
        std::string key() const { return station.empty() ? "NONE" : station; }
        const char* reason() const;
    };

    struct Options
    {
        bool configured = false;
        bool boundary = false;
        std::vector<Plan> plans;
        bool feasible() const;
        const char* reason() const;
    };

    Plan evaluate(const Profile& profile, ev_energy::RouteBudget budget,
                  const ev_energy::ChargingCurve* curve = nullptr);

    class Profiles
    {
    public:
        bool load(const RoadMap& road, const std::string& path, const std::string& purpose);
        Options forecast(const std::string& exit, const std::string& approach, double timeMs,
                         const ev_energy::RouteBudget& budget,
                         const ev_energy::ChargingCurve* curve = nullptr) const;
        bool empty() const { return _profiles.empty(); }

    private:
        std::string _purpose;
        std::map<std::string, std::vector<Profile>> _profiles;
    };
}

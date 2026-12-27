#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../EVRouteForecast.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../Lane.hpp"
#include "../ObjectManager.hpp"
#include "../RandomNumberGenerator.hpp"
#include "../RoadMap.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RouterDijkstra.hpp"
#include "../RouterManager.hpp"
#include "../RoutingNetwork.hpp"
#include "../RoutingNode.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../VehicleBehavior.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include "../VehicleEVEnergy.hpp"
#include "../VehicleGenerator.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include "route_measurements.hpp"
#include "charging_fixture.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <iomanip>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using Trial = VehicleEV::ChargingRouteTrial;
    using Status = Trial::Status;
    using route_test::Path;
    using route_test::metres;
    using route_test::seconds;

    class ChargingRoutesDriver : public AppCalc
    {
    public:
        bool prepare(const std::string& mode)
        {
            if (mode == "output")
            {
                return true; // Run the unmodified batch for CSV comparisons.
            }
            if (mode == "stranded") return checkStranded();
            if (mode == "energy-followers") return evaluateFollowers();
            if (mode == "energy-cache") return checkReload(false, true);
            if (mode.compare(0, 4, "aux-") == 0)
            {
                return checkRouteBudget(std::stoi(mode.substr(4)), mode);
            }
            if (mode == "usable" || mode == "drivetrain")
            {
                return checkRouteBudget(2000, mode);
            }
            if (mode == "cache" || mode == "cache-via")
            {
                // Run before any vehicle can populate the in-memory cache.
                return checkReload(mode == "cache-via");
            }
            auto* map = _simulator->roadMap();
            bool up;
            const auto* first = map->section("000001", "000010", up);
            auto& clock = getTimeManager();
            while (first && clock.time() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                    if (ev && ev->location()->section() == first
                        && !ev->location()->intersection() && ev->location()->tripLength() > 0)
                    {
                        return checkTrials(*ev, mode);
                    }
                }
            }
            return false;
        }

    private:
        bool checkStranded()
        {
            auto* map = _simulator->roadMap();
            const auto& live = getObjectManager().vehicles();
            if (!_simulator->run(2000) || live.size() != 1) return false;
            auto* ev = dynamic_cast<VehicleEV*>(live.front());
            if (!ev) return false;
            ev->addBatteryRemain(-ev->batteryRemain());

            // A queued request must not retire an EV waiting for or using a port.
            charging_test::FastPorts ports;
            ports.fill();
            auto& station = ports.station;
            station.addEV(ev);
            map->addStrandedAgent(ev);
            map->deleteStrandedAgents();
            if (live.size() != 1 || !ev->isWaiting() || ev->isChargingInCS()
                || station.waitingVehicles().size() != 3) return false;
            station.removeEV(&ports.first);
            map->addStrandedAgent(ev);
            map->deleteStrandedAgents();
            if (live.size() != 1 || !ev->isChargingInCS()
                || station.waitingVehicles().size() != 2) return false;
            station.removeEV(ev);
            station.removeEV(&ports.second);
            if (!station.waitingVehicles().empty()) return false;

            // Simulate both kinds of pending lane registration away from the EV.
            auto* other = map->intersection("000013")->lanes().begin()->second;
            other->putAgent(ev);
            other->registerAgentToAdd(ev);
            map->addStrandedAgent(ev);
            map->addStrandedAgent(ev);
            map->deleteStrandedAgents();
            if (!live.empty()) return false;
            for (auto* bundle : map->laneBundles())
            {
                for (const auto& entry : bundle->lanes())
                {
                    auto* lane = entry.second;
                    if (!lane->agents().empty()) return false;
                    lane->renewAgentOrder();
                    if (!lane->agents().empty()) return false;
                }
            }
            return true;
        }

        bool checkRouteBudget(int watts, const std::string& mode)
        {
            charging_test::TypeGenerator generator;
            struct Probe : VehicleEV
            {
                using VehicleEV::_checkRouteEnergy;
                void cruise() { _behavior.setVelocity(0.01); }
            } ev;
            generator._setVehicleBodyAttributes(&ev, VehicleType(VehicleCategory::EV, 1));

            // At 10 m/s the two flat sections and the junction use the same J/m.
            auto* map = _simulator->roadMap();
            const Path path {map->intersection("000001"), map->intersection("000010"),
                             map->intersection("000011")};
            for (std::size_t i = 1; i < path.size(); ++i)
            {
                auto* section = path[i - 1]->nextSection(path[i]);
                section->setSpeedLimit(section->isUp(path[i - 1], path[i]), 36);
            }
            Route route;
            route.addIntersections(path);
            const auto& body = *static_cast<const VehicleEVBodyProperty*>(ev.body());
            double reserveJ = 0;
            if (mode == "usable")
            {
                constexpr double usableJ = 54 * charging_test::joulesPerKWh;
                if (body.nominalBatteryCapacityWs() != 60 * charging_test::joulesPerKWh
                    || body.batteryCapacityWs() != usableJ
                    || !(ev.initialSOC() > 0 && ev.initialSOC() <= 1)
                    || std::abs(ev.batteryRemain() - ev.initialSOC() * usableJ) > 1e-6
                    || std::abs(ev.SOC() - ev.initialSOC()) > 1e-12)
                {
                    std::cerr << "Unexpected generated EV capacity or initial SoC\n";
                    return false;
                }
                // Reserve 10% of the usable 54 kWh once. The unavailable
                // 6 kWh is already excluded before applying the route policy.
                reserveJ = 5.4 * charging_test::joulesPerKWh;
            }
            const double ms = getTimeManager().unit();
            const double workJ = ev_energy::wheelWork(body, 0.01, 0, 0, ms).totalJ();
            ev.cruise();
            // The synthetic DRIVE grid at 36 km/h spans 0.55 to 0.75 over
            // 0 to 4 kW. Use wheel J/ms, independently of the table reader.
            const double efficiency = mode == "drivetrain"
                ? 0.55 + 0.05 * (workJ / ms) : body.mechanicalLoss();
            const double stepJ = -ev.applyDrivingEnergy(workJ).deltaJ;
            const double expectedJ = workJ / efficiency + watts * ms / 1000;
            if (!std::isfinite(stepJ) || std::abs(stepJ - expectedJ) > 1e-6)
            {
                return false;
            }
            // Bracket the full forecast to one joule with the driving result.
            const double demandJ = stepJ * metres(path, 2) / (0.01 * ms);
            const auto actual = ev.auxiliaryEnergy();
            for (int margin : {-1, 1, 1})
            {
                ev.addBatteryRemain(demandJ + reserveJ + margin - ev.batteryRemain());
                const double before = ev.batteryRemain();
                const Section* failed = nullptr;
                const auto status = ev._checkRouteEnergy(route, 0, path.back(), {}, failed);
                const auto& energy = ev.auxiliaryEnergy();
                if (status != (margin < 0 ? Status::BatteryInfeasible : Status::Valid)
                    || ev.batteryRemain() != before || energy.baseJ != actual.baseJ
                    || energy.hvacJ != actual.hvacJ || energy.stoppedBaseJ != actual.stoppedBaseJ
                    || energy.stoppedHvacJ != actual.stoppedHvacJ)
                {
                    return false;
                }
            }
            std::cout << "AUX_ROUTE watts=" << watts << " demand_j=" << demandJ << '\n';
            return true;
        }

        // Predict once after insertion, then measure the same remaining journey.
        // The fixture has no charging stops, route changes or stranded vehicles.
        bool evaluateFollowers()
        {
            struct Trip
            {
                double startJ;
                double lastJ;
                double predictedJ;
                std::size_t samples;
            };
            std::map<std::string, Trip> trips;
            const ulint dt = getTimeManager().unit();
            for (ulint time = dt; time < getGVManager().getMaxTime(); time += dt)
            {
                if (!_simulator->run(time)) return false;
                for (auto* item : getObjectManager().vehicles())
                {
                    const auto* ev = dynamic_cast<const VehicleEV*>(item);
                    if (!ev) return false;
                    auto found = trips.find(ev->id());
                    if (found != trips.end())
                    {
                        found->second.lastJ = ev->batteryRemain();
                        continue;
                    }
                    const auto& path = ev->globalRoute()->route().intersections();
                    if (path.size() < 3) return false;
                    const Path gates{path.front(), path.back()};
                    const EVRouteForecast forecast(*ev, path.back(), gates);
                    auto state = forecast.initial();
                    EVRouteForecast::Energy energy;
                    for (std::size_t i = 0; i + 1 < path.size(); ++i)
                    {
                        const Section* failed = nullptr;
                        if (forecast.advance(state, i ? path[i - 1] : nullptr, path[i],
                                             path[i + 1], failed, nullptr, &energy) != Status::Valid)
                        {
                            return false;
                        }
                    }
                    const double start = ev->batteryRemain();
                    trips.emplace(ev->id(), Trip{start, start, start - state.budget.remainingJ,
                                                 energy.section.samples});
                }
            }
            if (!getObjectManager().vehicles().empty()) return false;
            for (const auto& entry : trips)
            {
                const auto& v = entry.second;
                std::cout << std::setprecision(15) << "FOLLOWER " << entry.first
                          << " samples=" << v.samples << " predicted_wh=" << v.predictedJ / 3600
                          << " actual_wh=" << (v.startJ - v.lastJ) / 3600 << '\n';
            }
            return !trips.empty();
        }

        // Feed the same closed windows into a fresh path and a disk-cache hit.
        bool checkForecast(const Route& route, const Path& gates)
        {
            struct Probe : VehicleEV { using VehicleEV::_checkRouteEnergy; } ev;
            const VehicleType type("8-1");
            charging_test::TypeGenerator generator;
            if (!generator._setVehicleBodyAttributes(&ev, type)) return false;
            const auto& path = route.intersections();
            const auto publish = [&](ulint time, double scale) {
                getTimeManager().setTime(time);
                for (std::size_t i = 1; i < path.size(); ++i)
                {
                    auto* via = path[i];
                    auto* flow = via->linkFlowRecord(via->direction(path[i - 1]));
                    EVLinkEnergy::Totals leg;
                    for (int n = 0; n < 3; ++n)
                    {
                        leg.netJ = scale * 10000;
                        flow->completeEnergyLeg(type, EVLinkEnergy::SectionKey, leg);
                        if (i + 1 < path.size())
                        {
                            leg.netJ = scale * 1000;
                            flow->completeEnergyLeg(type, via->direction(path[i + 1]), leg);
                        }
                    }
                    flow->calcMacroQuantities();
                    flow->reset();
                    flow->recordPositionsInSection();
                }
            };
            publish(100, 1);
            const double totalJ = 65000; // Six sections and five turns.
            for (int margin : {-1, 1, 1})
            {
                ev.addBatteryRemain(totalJ + margin - ev.batteryRemain());
                const Section* failed = nullptr;
                const auto status = ev._checkRouteEnergy(route, 0, path.back(), gates, failed);
                if (status != (margin > 0 ? Status::Valid : Status::BatteryInfeasible)) return false;
            }
            const EVRouteForecast frozen(ev, path.back(), gates);
            publish(200, 2);
            for (int n = 0; n < 2; ++n)
            {
                auto state = frozen.initial();
                for (std::size_t i = 0; i + 1 < path.size(); ++i)
                {
                    const Section* failed = nullptr;
                    EVRouteForecast::Energy energy;
                    if (frozen.advance(state, i ? path[i - 1] : nullptr, path[i],
                                       path[i + 1], failed, nullptr, &energy) != Status::Valid
                        || energy.section.samples != 3 || energy.section.joules != 10000
                        || (i && (energy.crossing.samples != 3 || energy.crossing.joules != 1000)))
                    {
                        return false;
                    }
                }
                if (state.budget.remainingJ != 1) return false;
            }
            const Section* failed = nullptr;
            if (ev._checkRouteEnergy(route, 0, path.back(), gates, failed) != Status::BatteryInfeasible)
            {
                return false;
            }
            std::cout << "CACHE_ENERGY demand_j=" << totalJ << " samples=3\n";
            return true;
        }

        bool checkReload(bool via, bool energy = false)
        {
            // Re-inserting an identical route also increments its use count.
            // Count actual searches to distinguish a cache hit from a fresh route.
            struct Probe : RouterAStarHierarchy
            {
                unsigned int searches = 0;
                double _search(std::vector<RoutingNode*>& nodes) override
                {
                    ++searches;
                    return RouterAStarHierarchy::_search(nodes);
                }
            } router;

            Path path;
            for (const auto* id : {"000001", "000010", "000011", "000012",
                                   "000014", "000013", "000002"})
            {
                path.push_back(_simulator->roadMap()->intersection(id));
            }
            const Path gates = via ? Path{path[0], path[3], path[5], path[6]}
                                   : Path{path[0], path[6]};
            const auto& weights = _simulator->vehicleGenerator()->routingParams().at(0);
            const VehicleType type(VehicleCategory::EV, 1);
            RandomNumberGenerator rng;
            rng.reset();
            router.initialize(getRouterManager().routingNetwork(0));
            router.setInUseOn();
            router.setPreferredNetworkRank(1);
            router.setWeights(weights.data());
            router.setVehicleType(&type);
            router.setRandomNumberGenerator(&rng);
            const auto route = router.search(path[0], path[1], gates);
            // Five straight movements and two unserved passes (7 m and 30 m).
            const double expected = (metres(path, path.size() - 1) + 37) * weights[0]
                + 5 * weights[2];
            std::cout << "OD_CACHE searches=" << router.searches << " cost=" << route.cost()
                      << " expected=" << expected << '\n';
            return route.isValid() && route.intersections() == path
                && std::abs(route.cost() - expected) < 1e-7
                && (!energy || checkForecast(route, gates));
        }

        bool blockFinalApproach(VehicleEV& ev)
        {
            // After actual trip generation, block the last leg for all three
            // proposals. The router keeps its own copy of the section rule.
            bool up;
            auto* section = _simulator->roadMap()->section("000013", "000002", up);
            const auto& type = *ev.body()->type();
            if (!section || !section->permitsPassing(up, type))
            {
                return false;
            }
            auto* node = getRouterManager().routingNetwork(0)->convertS2N(section, up);
            if (!node || !node->permitsPassing(type))
            {
                return false;
            }
            section->addDeniedVehicleType(up, type);
            node->setProperty();
            return !node->permitsPassing(type) && !section->permitsPassing(up, type);
        }

        bool checkCosts(VehicleEV& ev, const Path& direct, const std::string& mode)
        {
            auto* map = _simulator->roadMap();
            const Path bypass {direct[0], direct[1], map->intersection("000021"),
                               map->intersection("000022"), direct[5], direct[6]};
            const bool avoid = mode == "expensive" || mode == "forbidden";
            const auto& expected = avoid ? bypass : direct;
            // Match the independent distance-only OD search, including cache reloads.
            const double total = metres(expected, expected.size() - 1)
                + (mode == "weighted" ? 7 + 30 : 0);
            const auto& active = ev.globalRoute()->route();
            if (active.intersections() != expected || !std::isfinite(active.cost())
                || std::abs(active.cost() - total) > 1e-6)
            {
                std::cerr << "OD cost " << active.cost() << " expected " << total << '\n';
                return false;
            }

            RouterAStar astar;
            RouterAStarHierarchy hierarchy;
            RouterDijkstra dijkstra;
            RouterBase* routers[] = {&astar, &hierarchy, &dijkstra};
            RandomNumberGenerator rng;
            rng.setEngine(new auto(ev.randomNumberGenerator()->engine()));
            const double offset = 17;
            for (auto* router : routers)
            {
                router->initialize(getRouterManager().routingNetwork(0));
                router->setInUseOn();
                const auto check = [&](const Path& path, const std::vector<size_t>& indices,
                                       const Intersection* service, double distance, double time) {
                    Path gates;
                    for (const auto i : indices)
                    {
                        gates.push_back(path[i]);
                    }
                    const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {distance, time};
                    router->setWeights(weights);
                    router->setVehicleType(ev.body()->type());
                    router->setRandomNumberGenerator(&rng);
                    if (router == &hierarchy)
                    {
                        hierarchy.setPreferredNetworkRank(1);
                    }
                    std::vector<double> costs, passCosts;
                    std::vector<unsigned int> counts;
                    const auto route = router->searchTrial(
                        path[0], path[1], gates, costs, offset, service, &counts, &passCosts);
                    if (mode == "forbidden" && !service && gates[1] == direct[3]
                        && gates.back() != direct[3])
                    {
                        // Making 12 mandatory alone does not override its ban.
                        return !route.isValid() && costs.empty() && counts.empty() && passCosts.empty();
                    }
                    const Path prefix(path.begin(), path.begin() + indices.back() + 1);
                    if (!route.isValid() || route.intersections() != prefix
                        || costs.size() != gates.size() || counts.size() != gates.size()
                        || passCosts.size() != gates.size() || route.cost() != costs.back())
                    {
                        std::cerr << "Unexpected path or prefix data in " << mode
                                  << " to " << gates.back()->id() << '\n';
                        return false;
                    }
                    for (size_t i = 0; i < indices.size(); ++i)
                    {
                        unsigned int count = 0;
                        double extra = 0;
                        // Only unserved crossings strictly before this gate are counted.
                        for (size_t j = 1; j < indices[i]; ++j)
                        {
                            if (path[j] == service || !dynamic_cast<const CSNodeFast*>(path[j]))
                            {
                                continue;
                            }
                            ++count;
                            if (mode == "weighted")
                            {
                                extra += path[j] == direct[2] ? 7 * distance + 13 * time
                                                              : 30 * distance + 45 * time;
                            }
                            else if (mode == "expensive")
                            {
                                extra += 3000 * distance + 1000 * time;
                            }
                        }
                        const double want = distance * (metres(path, indices[i]) - offset)
                            + time * seconds(path, indices[i], offset) + extra;
                        if (!std::isfinite(want) || counts[i] != count || !std::isfinite(passCosts[i])
                            || std::abs(passCosts[i] - extra) > 1e-6
                            || !std::isfinite(costs[i]) || std::abs(costs[i] - want) > 1e-6)
                        {
                            std::cerr << "Gate " << gates[i]->id() << " cost " << costs[i]
                                      << " expected " << want << " passage " << passCosts[i]
                                      << " expected " << extra << " count " << counts[i]
                                      << " expected " << count << '\n';
                            return false;
                        }
                    }
                    return true;
                };
                const auto last = expected.size() - 1;
                if (!check(expected, {1, last - 1, last}, nullptr, 1, 0))
                {
                    return false;
                }
                if (mode == "costs")
                {
                    continue;
                }

                // No waypoint, mandatory 12, terminal 12 and service at 12.
                if (!check(expected, {1, last}, nullptr, 1, 0)
                    || !check(direct, {1, 3, 5, 6}, nullptr, 1, 0)
                    || !check(direct, {1, 3}, nullptr, 1, 0)
                    || (dynamic_cast<const CSNodeFast*>(direct[2])
                        && !check(direct, {1, 2, 5, 6}, direct[2], 1, 0))
                    || (dynamic_cast<const CSNodeFast*>(direct[3])
                        && !check(direct, {1, 3, 5, 6}, direct[3], 1, 0)))
                {
                    return false;
                }
                if (mode == "weighted"
                    && (!check(direct, {1, 5, 6}, nullptr, 0, 2)
                        || !check(direct, {1, 2, 3, 5, 6}, nullptr, 2, 3)
                        || !check(direct, {1, 3, 5, 6}, direct[3], 2, 3)))
                {
                    return false;
                }
            }
            std::cout << "CS_PASSAGES " << map->csNodesFast().size() << '\n';
            return true;
        }

        bool checkTrials(VehicleEV& ev, const std::string& mode)
        {
            auto* map = _simulator->roadMap();
            auto* rear = map->intersection("000001");
            auto* front = map->intersection("000010");
            auto* a = map->intersection("000012");
            auto* b = map->intersection("000021");
            auto* waypoint = map->intersection("000013");
            auto* goal = map->intersection("000002");
            const bool noDirect = mode == "no_direct";
            if (mode == "costs" || mode == "passages" || mode == "weighted"
                || mode == "expensive" || mode == "forbidden")
            {
                return checkCosts(ev, {rear, front, map->intersection("000011"), a,
                                       map->intersection("000014"), waypoint, goal},
                                  mode);
            }
            if (noDirect)
            {
                // Require 13 on the already legal approach via 21. Searching to 13
                // without that stop chooses the shorter but trapped approach via 14.
                Path request {rear, waypoint, goal};
                ev.setInitialGates(request);
            }
            const auto& active = *ev.globalRoute();
            const auto original = active;
            if (!rear || !front || !a || !b || !waypoint || !goal
                || ev.location()->prevIntersection() != rear
                || original.gates() != Path{rear, waypoint, goal}
                || !original.route().isValid() || original.lastPassedGateIndex() != 0
                || ev.routingFailed())
            {
                return false;
            }

            const bool blocked = mode == "blocked";
            const bool badRank = mode == "bad_rank";
            const bool noB = mode == "no_b";
            if (blocked && !blockFinalApproach(ev))
            {
                return false;
            }
            if (noB)
            {
                // Even a failed trial for B must preserve an existing stop.
                ev.setTargetCS(a);
                ev.setRunningToCharge(true);
            }
            const auto* target = ev.targetCS();
            const auto* visited = ev.visitedCS();
            const bool heading = ev.isRunningToCharge();
            const double battery = ev.batteryRemain();
            const auto draws = ev.randomNumberGenerator()->numCalled();
            auto unchanged = [&]() {
                return active.route() == original.route()
                    && active.route().cost() == original.route().cost()
                    && active.gates() == original.gates()
                    && active.lastPassedGateIndex() == original.lastPassedGateIndex()
                    && active.lastPassedIntersectionIndex() == original.lastPassedIntersectionIndex()
                    && active.failedGoals() == original.failedGoals()
                    && active.numRerouting() == original.numRerouting()
                    && ev.targetCS() == target && ev.visitedCS() == visited
                    && ev.isRunningToCharge() == heading && !ev.routingFailed()
                    && !ev.isChargingInCS() && !ev.isWaiting() && ev.batteryRemain() == battery
                    && ev.randomNumberGenerator()->numCalled() == draws;
            };
            if (badRank)
            {
                try
                {
                    ev.setPreferredNetworkRank(0);
                    return false;
                }
                catch (const std::invalid_argument&)
                {
                    // Reject the setting before it corrupts subsequent valid trials.
                }
                const auto invalid = ev.trialChargingRoute(rear, front, nullptr);
                if (invalid.status != Status::InvalidInput || !invalid.canKeepCurrent
                    || ev.commitChargingRoute(invalid) || !unchanged())
                {
                    return false;
                }
            }
            const Path candidates = noDirect ? Path{b, goal} : Path{a, b, goal};
            for (const auto* candidate : candidates)
            {
                const Trial trial = ev.trialChargingRoute(rear, front, candidate);
                const Status expected = blocked || (noB && candidate == b)
                    || (noDirect && candidate == goal)
                        ? Status::NoRoute : Status::Valid;
                std::cerr << "CS_TRIAL " << candidate->id()
                          << " status=" << static_cast<int>(trial.status)
                          << " keep=" << trial.canKeepCurrent << " path=";
                for (const auto* step : trial.route.intersections())
                {
                    std::cerr << step->id() << ',';
                }
                std::cerr << '\n';
                if (!unchanged() || trial.status != expected
                    || trial.valid() != (expected == Status::Valid)
                    || trial.route.isValid() != trial.valid() || trial.canKeepCurrent != !blocked)
                {
                    return false;
                }
                if (!trial.valid())
                {
                    if (ev.commitChargingRoute(trial) || !unchanged())
                    {
                        return false;
                    }
                }
                else
                {
                    const Path gates = candidate == goal ? Path{front, waypoint, goal}
                                                        : Path{front, candidate, waypoint, goal};
                    if (trial.gates != gates || trial.target != candidate
                        || !std::isfinite(trial.route.cost()))
                    {
                        return false;
                    }
                    if (mode == "external")
                    {
                        const auto& profiles = map->externalCS();
                        const ev_energy::RouteBudget exit{36e6, 180e6, 9e6};
                        const auto inspect = [&](const char* from, double time) {
                            return profiles.forecast("000002", from, time, exit);
                        };
                        if (profiles.forecast("000001", "000010", 10000, exit).boundary
                            || inspect("000010", 10000).configured
                            || inspect("000013", 9999).configured
                            || !inspect("000013", 10000).configured
                            || inspect("000013", 86400000).configured) return false;
                        const auto& plans = trial.external.plans;
                        if (!trial.external.configured || plans.size() != 2
                            || !plans.back().feasible() || !plans.back().station.empty()
                            || trial.terminalTimeMs <= getTimeManager().time()
                            || std::abs(plans.back().finalJ - (trial.terminalEnergyJ - 3600000)) > 1e-5
                            || !unchanged()) return false;
                        std::cout << "EXTERNAL_TRIAL " << candidate->id()
                                  << " exit_ms=" << trial.terminalTimeMs
                                  << " exit_j=" << trial.terminalEnergyJ << '\n';
                    }
                    if (mode == "open" && candidate == a)
                    {
                        const auto& path = trial.route.intersections();
                        const double offset = ev.location()->distanceFromInflowBorder();
                        if (path.size() != 7 || path[3] != a
                            || std::abs(trial.costToTarget - (metres(path, 3) - offset)) > 1e-6
                            || std::abs(trial.route.cost() - (metres(path, 6) - offset)) > 1e-6)
                        {
                            std::cerr << "Station costs " << trial.costToTarget << ' '
                                      << trial.route.cost() << '\n';
                            return false;
                        }
                    }
                }
            }
            if (blocked || badRank)
            {
                const auto selection = ev.selectChargingRoute(
                    badRank ? nullptr : &VehicleEV::evalByRandom, rear, front);
                if (selection.valid() || selection.canKeepCurrent != !blocked
                    || selection.energyOnlyFailure || !unchanged())
                {
                    return false;
                }
            }
            if (noB)
            {
                // The active path and A lack energy, but B has no legal route.
                // Do not hide the latter behind a vehicle-local battery verdict.
                ev.addBatteryRemain(1 - battery);
                const auto mixed = ev.selectChargingRoute(&VehicleEV::evalByRandom, rear, front);
                ev.addBatteryRemain(battery - ev.batteryRemain());
                if (mixed.status != Status::NoRoute || mixed.canKeepCurrent
                    || mixed.energyOnlyFailure || !unchanged())
                {
                    return false;
                }
            }
            if (noDirect)
            {
                VehicleEV::ChargingCandidates candidates;
                const auto selection = ev.selectChargingRoute(
                    &VehicleEV::evalByCost, rear, front, &candidates);
                if (!selection.valid() || selection.target != b || !unchanged()
                    || candidates.plans.size() != 2 || candidates.options.size() != 1
                    || candidates.costs[0].delta != VehicleEV::CSCost::Delta::NoDirect
                    || candidates.plans[1].roadFound || !candidates.plans[0].visit.approach)
                {
                    return false;
                }
            }
            if (mode == "open")
            {
                VehicleEV::ChargingCandidates evaluated;
                for (int i = 0; i < 2; ++i)
                {
                    const auto chosen = ev.selectChargingRoute(
                        &VehicleEV::evalByCost, rear, front, &evaluated);
                    if (!chosen.valid() || !unchanged() || evaluated.options.size() != 3
                        || evaluated.plans.size() != 3 || evaluated.costs.size() != 3)
                        return false;
                    for (const auto& option : evaluated.options)
                    {
                        const auto& plan = evaluated.plans[option.index];
                        const auto& cost = evaluated.costs[option.index];
                        const auto& direct = evaluated.plans.back();
                        if (direct.target != goal || !plan.visit.approach
                            || plan.visit.arrivalJ <= 0 || plan.visit.departureJ < plan.visit.arrivalJ
                            || cost.route != plan.costToTarget
                            || cost.delta != VehicleEV::CSCost::Delta::Available
                            || std::abs(cost.deltaRoad - (plan.route.cost() - plan.passCostToGoal)
                                        + (direct.route.cost() - direct.passCostToGoal)) > 1e-7)
                            return false;
                    }
                }
                // An earlier proposal and the current (possibly cached) path
                // both expire when the battery cannot reach the first station.
                const auto plan = ev.trialChargingRoute(rear, front, a);
                // Disabling the energy constraint must not admit a stale service plan.
                auto* station = dynamic_cast<CSNodeFast*>(a);
                if (!station || !plan.valid())
                {
                    return false;
                }
                const double power = station->outPower();
                station->setOutPower(0);
                getGVManager().resetFlag("FLAG_CHECK_EV_ROUTE_ENERGY", false);
                const bool accepted = ev.commitChargingRoute(plan);
                getGVManager().resetFlag("FLAG_CHECK_EV_ROUTE_ENERGY", true);
                station->setOutPower(power);
                if (accepted || !unchanged())
                {
                    return false;
                }
                ev.addBatteryRemain(1 - battery);
                const auto rejected = ev.selectChargingRoute(
                    &VehicleEV::evalByRandom, rear, front, &evaluated);
                if (ev.commitChargingRoute(plan)
                    || !evaluated.options.empty() || evaluated.plans.size() != 2
                    || !evaluated.plans[0].roadFound || !evaluated.plans[0].energyChecked
                    || rejected.status != Status::BatteryInfeasible
                    || !rejected.energyOnlyFailure
                    || rejected.failedSection != rear->nextSection(front)
                    || rejected.target || rejected.canKeepCurrent || rejected.route.isValid()
                    || ev.randomNumberGenerator()->numCalled() != draws)
                {
                    return false;
                }
                ev.addBatteryRemain(battery - ev.batteryRemain());
                if (!unchanged())
                {
                    return false;
                }
                // An unknown forecast is distinct from a depleted battery.
                Section* first = rear->nextSection(front);
                const bool up = first->isUp(rear, front);
                const double speed = first->speedLimit(up);
                first->setSpeedLimit(up, 0);
                const auto missing = ev.trialChargingRoute(rear, front, a);
                const auto selection = ev.selectChargingRoute(&VehicleEV::evalByRandom, rear, front);
                first->setSpeedLimit(up, speed);
                if (missing.status != Status::MissingForecast || missing.canKeepCurrent
                    || selection.status != Status::MissingForecast || selection.energyOnlyFailure
                    || missing.failedSection != first || !unchanged())
                {
                    return false;
                }
                auto stale = ev.trialChargingRoute(rear, front, b);
                if (!stale.valid() || stale.gates.size() != 4)
                {
                    return false;
                }
                stale.gates.erase(stale.gates.end() - 2);
                if (ev.commitChargingRoute(stale) || !unchanged())
                {
                    return false;
                }
                // Change, repeat and cancel the optional stop, preserving mandatory progress.
                for (const auto* choice : {a, b, b, goal})
                {
                    const auto proposal = ev.trialChargingRoute(rear, front, choice);
                    if (!ev.commitChargingRoute(proposal) || ev.targetCS() != choice
                        || active.route() != proposal.route
                        || active.route().cost() != proposal.route.cost()
                        || active.gates() != original.gates() || active.lastPassedGateIndex() != 0
                        || active.lastPassedIntersectionIndex() != 0
                        || ev.visitedCS() || ev.randomNumberGenerator()->numCalled() != draws)
                    {
                        return false;
                    }
                }
            }
            return true;
        }
    };
}

int main(int argc, char* argv[])
{
    ChargingRoutesDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* mode = std::getenv("EMATES_TEST_INJECTION");
    if (!mode || !app.prepare(mode))
    {
        std::cerr << "Charging route trial or state check failed\n";
        return 2;
    }
    return app.batchRun();
}

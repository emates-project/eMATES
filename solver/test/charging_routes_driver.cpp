#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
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
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    using Trial = VehicleEV::ChargingRouteTrial;
    using Status = Trial::Status;
    using Path = std::vector<const Intersection*>;

    class ChargingRoutesDriver : public AppCalc
    {
    public:
        bool prepare(const std::string& mode)
        {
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

        // Measure the physical path independently of the routing links.
        static double metres(const Path& path, size_t last)
        {
            double length = 0;
            for (size_t i = 1; i <= last; ++i)
            {
                const auto* in = path[i - 1]->nextSection(path[i]);
                length += in->length();
                if (i < last)
                {
                    const auto* out = path[i]->nextSection(path[i + 1]);
                    length += path[i]->length(path[i]->direction(in), path[i]->direction(out));
                }
            }
            return length;
        }

        bool checkCosts(VehicleEV& ev, const Path& expected, bool passages)
        {
            // Only crossings strictly before the gate incur a passage cost.
            // Arrival at a gate has not traversed that intersection yet.
            const auto costTo = [&](size_t gate, const Intersection* service) {
                double cost = metres(expected, gate);
                for (size_t i = 1; i < gate; ++i)
                {
                    if (expected[i] != service && dynamic_cast<const CSNodeFast*>(expected[i]))
                    {
                        cost += CS_ENTRY_PENALTY;
                    }
                }
                return cost;
            };
            const double total = costTo(6, nullptr);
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
            const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {1};
            const double offset = 17;
            for (auto* router : routers)
            {
                router->initialize(getRouterManager().routingNetwork(0));
                router->setInUseOn();
                const auto check = [&](const std::vector<size_t>& indices,
                                       const Intersection* service) {
                    Path gates;
                    for (const auto i : indices)
                    {
                        gates.push_back(expected[i]);
                    }
                    router->setWeights(weights);
                    router->setVehicleType(ev.body()->type());
                    router->setRandomNumberGenerator(&rng);
                    if (router == &hierarchy)
                    {
                        hierarchy.setPreferredNetworkRank(1);
                    }
                    std::vector<double> costs;
                    std::vector<unsigned int> counts;
                    const auto route = router->searchTrial(
                        expected[0], expected[1], gates, costs, offset, service, &counts);
                    if (!route.isValid() || route.intersections() != expected
                        || costs.size() != gates.size() || counts.size() != gates.size()
                        || route.cost() != costs.back())
                    {
                        return false;
                    }
                    for (size_t i = 0; i < indices.size(); ++i)
                    {
                        const double want = costTo(indices[i], service) - offset;
                        const double road = metres(expected, indices[i]) - offset;
                        if (!std::isfinite(costs[i]) || std::abs(costs[i] - want) > 1e-6
                            || std::abs(costs[i] - counts[i] * CS_ENTRY_PENALTY - road) > 1e-6)
                        {
                            std::cerr << "Gate " << gates[i]->id() << " cost " << costs[i]
                                      << " expected " << want << '\n';
                            return false;
                        }
                    }
                    return true;
                };
                if (!check({1, 5, 6}, nullptr))
                {
                    return false;
                }
                if (passages)
                {
                    // Compare an unsplit route, a mandatory stop at 12, and actual
                    // service at 12. Only service removes that one passage penalty.
                    if (!check({1, 6}, nullptr) || !check({1, 3, 5, 6}, nullptr)
                        || (dynamic_cast<const CSNodeFast*>(expected[2])
                            && !check({1, 2, 5, 6}, expected[2]))
                        || (dynamic_cast<const CSNodeFast*>(expected[3])
                            && !check({1, 3, 5, 6}, expected[3])))
                    {
                        return false;
                    }
                }
            }
            if (passages)
            {
                std::cout << "CS_PASSAGES " << _simulator->roadMap()->csNodesFast().size() << '\n';
            }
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
            if (mode == "costs" || mode == "passages")
            {
                return checkCosts(ev, {rear, front, map->intersection("000011"), a,
                                       map->intersection("000014"), waypoint, goal},
                                  mode == "passages");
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
            if (badRank)
            {
                ev.setPreferredNetworkRank(0);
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
            const Path candidates = noDirect ? Path{b, goal} : Path{a, b, goal};
            for (const auto* candidate : candidates)
            {
                const Trial trial = ev.trialChargingRoute(rear, front, candidate);
                const Status expected = badRank ? Status::InvalidInput
                    : blocked || (noB && candidate == b) || (noDirect && candidate == goal)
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
                const auto selection = ev.selectChargingRoute(&VehicleEV::evalByRandom, rear, front);
                if (selection.valid() || selection.canKeepCurrent != !blocked || !unchanged())
                {
                    return false;
                }
            }
            if (noDirect)
            {
                const auto selection = ev.selectChargingRoute(&VehicleEV::evalByCost, rear, front);
                if (!selection.valid() || selection.target != b || !unchanged())
                {
                    return false;
                }
            }
            if (mode == "open")
            {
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

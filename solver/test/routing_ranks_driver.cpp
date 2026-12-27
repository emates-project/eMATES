#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../EVRouteForecast.hpp"
#include "../RoutingLink.hpp"
#include "../Intersection.hpp"
#include "../ObjectManager.hpp"
#include "../RandomNumberGenerator.hpp"
#include "../RoadMap.hpp"
#include "../RouteCacheManager.hpp"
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
#include "charging_fixture.hpp"
#include "route_measurements.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
    using route_test::Path;
    using route_test::metres;
    using route_test::seconds;

    // Standard A* can still climb to rank 1. Keep this control on physical roads.
    struct FlatAStar : RouterAStar
    {
        bool _canExpandUpward(const RoutingNode*) const override { return false; }
        bool _canExpandHorizontally(const RoutingNode* node, const RoutingLink* link) const override
        {
            return _passesTraversalChecks(node, link);
        }
    };

    // A preferred rank alone does not prove that the chosen path used it.
    class TracedHierarchy : public RouterAStarHierarchy
    {
    public:
        unsigned int aggregateRank = 0;
        const RoutingLink* aggregate = nullptr;
        unsigned int searches = 0;
        unsigned int aggregateStops = 0;
        unsigned int directStops = 0;
        unsigned int transferStops = 0;
        bool finiteEstimates = true;
        mutable bool delegated = false;

        bool rejectsZero()
        {
            const int rank = preferredNetworkRank();
            try
            {
                setPreferredNetworkRank(0);
            }
            catch (const std::invalid_argument&)
            {
                return rank > 0 && preferredNetworkRank() == rank;
            }
            return false;
        }

    protected:
        double _search(std::vector<RoutingNode*>& nodes) override
        {
            ++searches;
            return RouterAStarHierarchy::_search(nodes);
        }

        double _calcEstimatedCost(double cost, NodeStatusAStar* next,
                                  const RoutingLink* link) override
        {
            const double estimate = RouterAStarHierarchy::_calcEstimatedCost(cost, next, link);
            finiteEstimates = finiteEstimates && std::isfinite(estimate);
            return estimate;
        }

        bool _canExpandHorizontally(const RoutingNode* node, const RoutingLink* link) const override
        {
            const bool expand = RouterAStarHierarchy::_canExpandHorizontally(node, link);
            if (node->networkRank() == 0 && node->upperNode() && link->endNode()->upperNode()
                && !expand && node->upwardLink() && _canExpandUpward(node))
            {
                delegated = true;
            }
            return expand;
        }

        void _extractSearchResult(std::vector<RoutingNode*>& result,
                                  const NodeStatusAStar* start,
                                  const NodeStatusAStar* goal) override
        {
            aggregateRank = 0;
            aggregate = nullptr;
            aggregateStops = directStops = transferStops = 0;
            for (const auto* n = goal; n != start; n = _snodes.at(n->prevId()))
            {
                const auto* prev = _snodes.at(n->prevId())->routingNode();
                const auto* link = n->routingNode()->inLink(prev);
                if (prev->networkRank() != n->routingNode()->networkRank())
                {
                    transferStops += link->stations().size();
                }
                else if (link->isAggregatedLink())
                {
                    aggregateStops += link->stations().size();
                }
                else
                {
                    directStops += link->stations().size();
                }
                if (link->isAggregatedLink() && prev->networkRank() > aggregateRank)
                {
                    aggregateRank = prev->networkRank();
                    aggregate = link;
                }
            }
            RouterAStar::_extractSearchResult(result, start, goal);
        }
    };

    template <class Search>
    bool checkStations(const Path& path, unsigned int stationCount, Search search)
    {
        // Keep the oracle independent of both the aggregate and the expanded route.
        struct Stop
        {
            size_t index;
            double metres, seconds;
        };
        const Stop stops[] = {{2, 7, 13}, {4, 30, 45}, {5, 80, 90}}; // 11, 12, 14
        if (path.size() != 8 || (stationCount != 0 && stationCount != 1 && stationCount != 3))
        {
            return false;
        }
        const double weights[][2] = {{1, 0}, {0, 1}, {2, 3}};
        for (const auto& w : weights)
        {
            const auto check = [&](const std::vector<size_t>& indices, const Intersection* service) {
                Path gates;
                for (const auto i : indices)
                {
                    gates.push_back(path[i]);
                }
                std::vector<double> costs, passCosts;
                std::vector<unsigned int> counts;
                const auto route = search(gates, service, w[0], w[1], costs, counts, passCosts);
                const Path prefix(path.begin(), path.begin() + indices.back() + 1);
                if (!route.isValid() || route.intersections() != prefix
                    || costs.size() != gates.size() || counts.size() != gates.size()
                    || passCosts.size() != gates.size() || route.cost() != costs.back())
                {
                    std::cerr << "Unexpected path or gate data to " << gates.back()->id() << '\n';
                    return false;
                }
                for (size_t i = 0; i < indices.size(); ++i)
                {
                    unsigned int count = 0;
                    double extra = 0;
                    for (unsigned int j = 0; j < stationCount; ++j)
                    {
                        const auto& stop = stops[j];
                        // Arrival at a gate is free. Count its departure unless served.
                        if (stop.index < indices[i] && path[stop.index] != service)
                        {
                            ++count;
                            extra += w[0] * stop.metres + w[1] * stop.seconds;
                        }
                    }
                    const double want = w[0] * metres(path, indices[i])
                        + w[1] * seconds(path, indices[i], 0) + extra;
                    if (counts[i] != count || !std::isfinite(passCosts[i])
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
            if (!check({1, 7}, nullptr) || !check({1, 2, 4, 5, 7}, nullptr))
            {
                return false;
            }
            for (unsigned int j = 0; j < stationCount; ++j)
            {
                const auto k = stops[j].index;
                if (!check({1, k}, nullptr) || !check({1, k, 7}, path[k]))
                {
                    return false;
                }
            }
        }
        return true;
    }

    class RankDriver : public AppCalc
    {
        bool checkHill(const Path& path)
        {
            using Trial = VehicleEV::ChargingRouteTrial;
            constexpr double kWh = charging_test::joulesPerKWh;
            struct Probe : VehicleEV
            {
                void install(const Route& route)
                {
                    const auto& path = route.intersections();
                    _globalRoute.setGates({path.front(), path.back()});
                    _globalRoute.replaceRemainingRoute(route);
                }
            } ev;
            charging_test::TypeGenerator generator;
            if (!generator._setVehicleBodyAttributes(&ev, VehicleType(VehicleCategory::EV, 1)))
            {
                return false;
            }

            // A net-only check would accept 4 kWh. Verify that the descent really
            // credits energy and that the climb alone exceeds the smaller budget.
            const Path gates {path[1], path.back()};
            ev.addBatteryRemain(8 * kWh - ev.batteryRemain());
            EVRouteForecast forecast(ev, path.back(), gates);
            auto state = forecast.initial();
            std::vector<double> remaining {state.budget.remainingJ};
            for (size_t i = 0; i + 1 < path.size(); ++i)
            {
                const Section* failed = nullptr;
                if (forecast.advance(state, i ? path[i - 1] : nullptr, path[i], path[i + 1], failed)
                    != Trial::Status::Valid)
                {
                    std::cerr << "Reference forecast failed at " << path[i]->id() << '\n';
                    return false;
                }
                remaining.push_back(state.budget.remainingJ);
            }
            const double uphill = (remaining[2] - remaining[3]) / kWh;
            const double recovered = (remaining[4] - remaining[3]) / kWh;
            const double net = (remaining.front() - remaining.back()) / kWh;
            std::cout << "Hill forecast [kWh] uphill=" << uphill << " recovered=" << recovered
                      << " trip_net=" << net << '\n';
            if (!(uphill > 4 && recovered > 0 && net < 4))
            {
                std::cerr << "Fixture no longer distinguishes net and ordered energy\n";
                return false;
            }

            const auto* climb = path[2]->nextSection(path[3]);
            const auto* descent = path[3]->nextSection(path[4]);
            const double distance = metres(path, path.size() - 1);
            const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {1};
            RandomNumberGenerator rng;
            rng.reset();
            RouterDijkstra reference; // No heuristic or rank penalties.
            FlatAStar flat;
            TracedHierarchy hierarchy;
            RouterBase* routers[] = {&reference, &flat, &hierarchy};
            for (auto* router : routers)
            {
                router->initialize(getRouterManager().routingNetwork(0));
                router->setInUseOn();
                // Trials always bypass the cache. Populate it with the first
                // ordinary search, then alternate the charge on actual hits.
                for (int run = 0; run < (router == &hierarchy ? 5 : 2); ++run)
                {
                    const bool low = run % 2 == 0;
                    ev.addBatteryRemain((low ? 4 : 8) * kWh - ev.batteryRemain());
                    router->setWeights(weights);
                    router->setVehicleType(ev.body()->type());
                    router->setRandomNumberGenerator(&rng);
                    hierarchy.setPreferredNetworkRank(2);
                    std::vector<double> costs;
                    const Route route = run < 2
                        ? router->searchTrial(path[0], path[1], gates, costs)
                        : router->search(path[0], path[1], gates);
                    getRouteCacheManager().renewContainers();
                    if (!route.isValid() || route.intersections() != path
                        || !std::isfinite(route.cost()) || std::abs(route.cost() - distance) > 1e-6)
                    {
                        std::cerr << "Hill route or road cost mismatch on run " << run << '\n';
                        return false;
                    }
                    ev.install(route);
                    Trial failure;
                    if (ev.canKeepChargingRoute(path[0], path[1], &failure) == low
                        || (low && (failure.status != Trial::Status::BatteryInfeasible
                                    || failure.failedSection != climb)))
                    {
                        std::cerr << "Hill feasibility mismatch on run " << run << '\n';
                        return false;
                    }
                    if (low)
                    {
                        // With constraints disabled, retain the same path and road cost.
                        auto& gv = AppMates::getGVManager();
                        gv.resetFlag("FLAG_CHECK_EV_ROUTE_ENERGY", false);
                        const bool kept = ev.canKeepChargingRoute(path[0], path[1]);
                        gv.resetFlag("FLAG_CHECK_EV_ROUTE_ENERGY", true);
                        const auto& active = ev.globalRoute()->route();
                        if (!kept || active.intersections() != path || active.cost() != route.cost())
                        {
                            std::cerr << "Legacy route changed on run " << run << '\n';
                            return false;
                        }
                    }
                }
            }
            // Two trials and one cache fill. No new search on either hit.
            if (hierarchy.searches != 3 || hierarchy.aggregateRank != 2 || !hierarchy.aggregate)
            {
                std::cerr << "Unexpected hierarchy searches or rank: " << hierarchy.searches
                          << " / " << hierarchy.aggregateRank << '\n';
                return false;
            }
            const auto& inside = hierarchy.aggregate->includedLowestNodes();
            for (size_t i = 1; i < inside.size(); ++i)
            {
                if (inside[i - 1]->section() == climb && inside[i]->section() == descent)
                {
                    return true;
                }
            }
            std::cerr << "Climb and descent must share one aggregate\n";
            return false;
        }

    public:
        bool check(const std::string& turns)
        {
            Path path;
            for (const auto* id : {"000001", "000010", "000011", "000015",
                                   "000012", "000014", "000013", "000002"})
            {
                path.push_back(_simulator->roadMap()->intersection(id));
            }
            if (std::getenv("EMATES_TEST_HILL"))
            {
                return checkHill(path); // Start with an empty in-memory cache.
            }
            if (!_simulator->run(2000) || getObjectManager().vehicles().size() != 1
                || turns.size() != 3)
            {
                return false;
            }
            auto* ev = dynamic_cast<VehicleEV*>(getObjectManager().vehicles().front());
            if (!ev)
            {
                return false;
            }
            const auto* count = std::getenv("EMATES_TEST_STATIONS");
            const unsigned int stops = count ? std::stoul(count) : 0;
            if (_simulator->roadMap()->csNodesFast().size() != stops)
            {
                return false;
            }
            const bool narrow = std::getenv("EMATES_TEST_NARROW") != nullptr;
            RandomNumberGenerator rng;
            rng.setEngine(new auto(ev->randomNumberGenerator()->engine()));
            RouterDijkstra base;
            RouterAStar astar;
            TracedHierarchy hierarchy;
            RouterBase* routers[] = {&base, &astar, &hierarchy};
            for (auto* router : routers)
            {
                router->initialize(getRouterManager().routingNetwork(0));
                router->setInUseOn();
                if (router == &hierarchy && !hierarchy.rejectsZero())
                {
                    return false;
                }
                for (int rank = 1; rank <= (router == &hierarchy ? 2 : 1); ++rank)
                {
                    hierarchy.delegated = false;
                    const auto configure = [&](const double* weights) {
                        router->setWeights(weights);
                        router->setVehicleType(ev->body()->type());
                        router->setRandomNumberGenerator(&rng);
                        hierarchy.setPreferredNetworkRank(rank);
                    };
                    if (count)
                    {
                        bool traced = true;
                        const auto search = [&](const Path& gates, const Intersection* service,
                            double distance, double time, std::vector<double>& costs,
                            std::vector<unsigned int>& counts, std::vector<double>& fees) {
                            const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {distance, time};
                            configure(weights);
                            auto trial = router->searchTrial(
                                path[0], path[1], gates, costs, 0, service, &counts, &fees);
                            // Splitting the trip can force a descent before a gate.
                            // Check link composition on the unsplit through route only.
                            if (router == &hierarchy && gates.size() == 2 && gates.back() == path.back())
                            {
                                const unsigned int direct = stops && !(narrow && rank == 2) ? 1 : 0;
                                traced = traced && hierarchy.aggregateRank == unsigned(rank)
                                    && hierarchy.directStops == direct
                                    && hierarchy.aggregateStops == stops - direct
                                    && hierarchy.transferStops == 0;
                            }
                            return trial;
                        };
                        if (!checkStations(path, stops, search) || !traced)
                        {
                            std::cerr << "Station check failed, rank " << rank << " stops " << stops << '\n';
                            return false;
                        }
                        continue;
                    }
                    const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {1, 0, 2, 7, 13};
                    configure(weights);
                    std::vector<double> costs;
                    const auto route = router->searchTrial(
                        path[0], path[1], {path[1], path.back()}, costs);
                    // 10, 15 and 13 are straight. 11, 12 and 14 use the input table.
                    double want = metres(path, path.size() - 1) + 3 * 2;
                    for (char turn : turns)
                    {
                        want += turn == 's' ? 2 : turn == 'l' ? 7 : 13;
                    }
                    if (!route.isValid() || route.intersections() != path
                        || !std::isfinite(route.cost()) || std::abs(route.cost() - want) > 1e-6
                        || (router == &hierarchy && (!hierarchy.delegated
                            || !hierarchy.finiteEstimates || hierarchy.aggregateRank != unsigned(rank))))
                    {
                        std::cerr << "Movements " << turns << " rank " << hierarchy.aggregateRank
                                  << " cost " << route.cost() << " expected " << want << '\n';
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
    RankDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* turns = std::getenv("EMATES_TEST_TURNS");
    if (!turns || !app.check(turns))
    {
        return 1;
    }
    std::cout << "RANKS OK\n";
    return 0;
}

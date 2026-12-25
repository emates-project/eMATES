#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../RoutingLink.hpp"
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

    // A preferred rank alone does not prove that the chosen path used it.
    class TracedHierarchy : public RouterAStarHierarchy
    {
    public:
        unsigned int aggregateRank = 0;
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
    public:
        bool check(const std::string& turns)
        {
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
            Path path;
            for (const auto* id : {"000001", "000010", "000011", "000015",
                                   "000012", "000014", "000013", "000002"})
            {
                path.push_back(_simulator->roadMap()->intersection(id));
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

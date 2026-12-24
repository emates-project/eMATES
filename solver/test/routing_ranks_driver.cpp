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
#include <string>
#include <vector>

namespace
{
    using route_test::Path;
    using route_test::metres;

    // A preferred rank alone does not prove that the chosen path used it.
    class TracedHierarchy : public RouterAStarHierarchy
    {
    public:
        unsigned int aggregateRank = 0;

    protected:
        void _extractSearchResult(std::vector<RoutingNode*>& result,
                                  const NodeStatusAStar* start,
                                  const NodeStatusAStar* goal) override
        {
            aggregateRank = 0;
            for (const auto* n = goal; n != start; n = _snodes.at(n->prevId()))
            {
                const auto* prev = _snodes.at(n->prevId())->routingNode();
                const auto* link = n->routingNode()->inLink(prev);
                if (link->isAggregatedLink() && prev->networkRank() > aggregateRank)
                {
                    aggregateRank = prev->networkRank();
                }
            }
            RouterAStar::_extractSearchResult(result, start, goal);
        }
    };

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
                for (int rank = 1; rank <= (router == &hierarchy ? 2 : 1); ++rank)
                {
                    const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {1, 0, 2, 7, 13};
                    router->setWeights(weights);
                    router->setVehicleType(ev->body()->type());
                    router->setRandomNumberGenerator(&rng);
                    hierarchy.setPreferredNetworkRank(rank);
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
                        || (router == &hierarchy && hierarchy.aggregateRank != unsigned(rank)))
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

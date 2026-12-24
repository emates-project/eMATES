#include "../AppMates.hpp"
#include "../GVInitializer.hpp"
#include "../Intersection.hpp"
#include "../RandomSeedManager.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RouterDijkstra.hpp"
#include "../RoutingLink.hpp"
#include "../RoutingNode.hpp"
#include "../Section.hpp"
#include <iostream>

namespace
{
    template <class Router>
    struct Probe : Router
    {
        using Router::_canExpandHorizontally;
    };

    template <class Router>
    int checkRouter(const char* name, RoutingNode& start, RoutingNode& end,
                    const RoutingLink& link, RoutingNode& upperStart,
                    RoutingNode& upperEnd, const RoutingLink& upperLink)
    {
        RandomNumberGenerator rng;
        rng.reset();
        Probe<Router> router;
        router.setInUseOn();
        router.setRandomNumberGenerator(&rng);
        int failures = 0;
        auto check = [&](const RoutingNode& node, const RoutingLink& edge,
                         const VehicleType& type, bool expected, int draws) {
            router.setVehicleType(&type);
            const auto before = rng.numCalled();
            const bool expand = router._canExpandHorizontally(&node, &edge);
            const auto used = rng.numCalled() - before;
            if (expand != expected || used != static_cast<unsigned int>(draws))
            {
                std::cerr << name << " rank " << node.networkRank()
                          << " upper " << !!node.upperNode() << "/"
                          << !!edge.endNode()->upperNode() << " type " << type
                          << ": expand=" << expand << " draws=" << used
                          << " expected " << expected << "/" << draws << '\n';
                ++failures;
            }
        };

        const auto car = VehicleCategory::PASSENGER;
        for (bool first : {false, true})
        {
            for (bool second : {false, true})
            {
                start.setUpperNode(first ? &upperStart : nullptr);
                end.setUpperNode(second ? &upperEnd : nullptr);
                const bool delegated = first && second;
                check(start, link, {car, 0}, !delegated, 0); // unrestricted
                check(start, link, {car, 1}, false, 0);      // section denied
                check(start, link, {car, 2}, false, 0);      // turn denied
                check(start, link, {car, 3}, false, 0);      // zero
                check(start, link, {car, 4}, !delegated, 0); // one

                // Replay the same first draw without assuming a particular seed sequence.
                for (unsigned int seed : {1u, 2u, 3u, 4u})
                {
                    rng.engine().seed(seed);
                    const double draw = rng.uniform();
                    rng.engine().seed(seed);
                    check(start, link, {car, 5}, !delegated && draw <= 0.5,
                          delegated ? 0 : 1);
                }
            }
        }

        // Higher ranks already consumed a draw even at probability zero or one.
        check(upperStart, upperLink, {car, 0}, true, 1);
        check(upperStart, upperLink, {car, 1}, false, 0);
        check(upperStart, upperLink, {car, 2}, false, 0);
        check(upperStart, upperLink, {car, 3}, false, 1);
        check(upperStart, upperLink, {car, 4}, true, 1);
        return failures;
    }
}

int main()
{
    AppMates app(3600000);
    app.getGVManager().setNewFlag("FLAG_VERBOSE", false);
    GVInitializer::initialize("./", 1);
    app.getRandomSeedManager().setGlobalSeed(1);

    // Two sections and a straight turn through B.
    using Point = amu::geometry::AmuPoint;
    Intersection a("000001", "11", nullptr), b("000002", "1111", nullptr),
        c("000003", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(new RelativeDirectionTable2Way);
    c.setRDTable(nullptr);
    a.setCenter(Point(0, 0, 0));
    b.setCenter(Point(100, 0, 0));
    c.setCenter(Point(200, 0, 0));
    a.setNext(&b);
    b.setNext(&a);
    b.setNext(&c);
    c.setNext(&b);
    Section ab("000001000002", &a, &b, nullptr);
    Section bc("000002000003", &b, &c, nullptr);
    a.setNextSection(0, &ab);
    b.setNextSection(0, &ab);
    b.setNextSection(1, &bc);
    c.setNextSection(0, &bc);
    ab.setCenter(Point(50, 0, 0));
    bc.setCenter(Point(150, 0, 0));
    ab.addVertex(Point(5, -3, 0));
    ab.addVertex(Point(5, 3, 0));
    ab.addVertex(Point(95, 3, 0));
    ab.addVertex(Point(95, -3, 0));
    ab.calcLength();
    b.addVertex(Point(95, -3, 0));
    b.addVertex(Point(95, 3, 0));
    b.addVertex(Point(105, 3, 0));
    b.addVertex(Point(105, -3, 0));
    b.addBorder(new Border(Point(95, -3, 0), Point(95, 3, 0), 0), 0);
    b.addBorder(new Border(Point(105, 3, 0), Point(105, -3, 0), 0), 2);

    const auto car = VehicleCategory::PASSENGER;
    ab.addDeniedVehicleType(true, {car, 1});
    b.addDeniedVehicleType(&a, &c, {car, 2});
    ab.addRoutingProbability(true, {car, 3}, 0.0);
    ab.addRoutingProbability(true, {car, 4}, 1.0);
    ab.addRoutingProbability(true, {car, 5}, 0.5);

    RoutingNode start(&ab, true), end(&bc, true);
    start.setProperty();
    end.setProperty();
    RoutingLink link(&b, &start, &end);
    link.setLinkType(RoutingLink::RoutingLinkType::FLAT);
    link.setProperty();

    RoutingNode upperStart(&ab, true), upperEnd(&bc, true);
    upperStart.setNetworkRank(1);
    upperEnd.setNetworkRank(1);
    upperStart.setProperty();
    upperEnd.setProperty();
    RoutingLink upperLink(nullptr, &upperStart, &upperEnd);
    upperLink.setRank(1);
    upperLink.setLinkType(RoutingLink::RoutingLinkType::FLAT);
    upperLink.addLowerLink(&link);
    upperLink.setProperty();

    int errors = checkRouter<RouterAStarHierarchy>(
        "hierarchical A*", start, end, link, upperStart, upperEnd, upperLink);
    errors += checkRouter<RouterAStar>(
        "A*", start, end, link, upperStart, upperEnd, upperLink);
    errors += checkRouter<RouterDijkstra>(
        "Dijkstra", start, end, link, upperStart, upperEnd, upperLink);
    return errors == 0 ? 0 : 1;
}

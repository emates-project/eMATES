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
#include <type_traits>

namespace
{
    template <class Router>
    struct Probe : Router
    {
        using Router::_beginLeg;
        using Router::_canAcceptGoal;
        using Router::_canExpandHorizontally;
        using Router::_goalNodes;
        using Router::_passesTraversalChecks;
        using Router::_resetStatus;
        using Router::_search;
        using Router::_startNode;
    };

    template <class Router>
    int checkApproaches(const char* name, RoutingNode& start, RoutingNode& end,
                        const RoutingLink& link, RoutingNode& upperStart)
    {
        // Start and goal coincide. With no outgoing edges the queue must
        // drain for either outcome, without any unrelated traversal draws.
        RoutingNetwork network;
        auto* only = new RoutingNode(start.section(), true);
        only->setLowestNode(only);
        only->setProperty();
        network.addNode(only);
        RandomNumberGenerator rng;
        rng.reset();
        Probe<Router> router;
        router.initialize(&network);
        router.setInUseOn();
        int failures = 0;
        auto expect = [&](bool ok, const char* what) {
            if (!ok)
            {
                std::cerr << name << ": " << what << '\n';
                ++failures;
            }
        };
        const auto car = VehicleCategory::PASSENGER;
        for (unsigned int model : {1u, 0u, 3u, 4u, 2u})
        {
            const VehicleType type(car, model);
            router.setVehicleType(&type);
            router.setRandomNumberGenerator(&rng);
            router._startNode = only;
            router._goalNodes = {only};
            std::vector<RoutingNode*> path;
            const auto before = rng.numCalled();
            const double cost = router._search(path);
            const bool allowed = model != 1 && model != 3;
            // Even with no outgoing movements the terminal section is charged.
            expect(allowed ? path.size() == 1 && path.back() == only
                               && cost == only->section()->length()
                           : path.empty() && cost == DBL_MAX, "terminal access");
            expect(rng.numCalled() == before, "deterministic goal drew a number");
            router._resetStatus();
        }

        // The aggregate includes a section with p=0.25 after the waypoint.
        RoutingNode next(end.section(), false);
        RoutingLink onward(nullptr, &end, &next);
        RoutingLink aggregate(nullptr, &upperStart, &next);
        aggregate.setRank(1);
        aggregate.addLowerLink(&link);
        aggregate.addLowerNode(&end);
        aggregate.addLowerLink(&onward);
        aggregate.setProperty();
        const VehicleType type(car, 5);
        bool accepted = false, rejected = false, stricter = false;
        for (unsigned int seed = 1; seed <= 32; ++seed)
        {
            router.setVehicleType(&type);
            router.setRandomNumberGenerator(&rng);
            rng.engine().seed(seed);
            const double draw = rng.uniform();
            rng.engine().seed(seed);
            const auto before = rng.numCalled();
            router._goalNodes = {&start};
            expect(!router._canAcceptGoal(&end), "non-goal accepted");
            expect(rng.numCalled() == before, "non-goal drew a number");
            const bool pass = draw <= 0.5;
            expect(router._canAcceptGoal(&upperStart) == pass, "upper goal");
            expect(router._canAcceptGoal(&start) == pass, "repeated goal");
            expect(router._passesTraversalChecks(&start, &link) == pass,
                   "outgoing link on first leg");
            if (pass)
            {
                accepted = true;
                stricter |= draw > 0.25;
                router._startNode = &start;
                router._beginLeg(&start);
                expect(router._passesTraversalChecks(&start, &link), "waypoint");
                expect(router._passesTraversalChecks(&upperStart, &aggregate)
                           == (draw <= 0.25), "stricter outgoing probability");
            }
            else
            {
                rejected = true;
            }
            expect(rng.numCalled() == before + 1, "expected one approach draw");
            // A later visit or a changed starting direction cannot use this draw.
            router._startNode = &end;
            router._beginLeg(&start);
            router._canAcceptGoal(&start);
            expect(rng.numCalled() == before + 2, "stale draw on a later visit");
            router._startNode = &start;
            router._beginLeg(nullptr);
            router._canAcceptGoal(&start);
            expect(rng.numCalled() == before + 3, "stale draw after a cached leg");
            router._resetStatus();
        }
        expect(accepted && rejected && stricter, "incomplete sampling coverage");
        return failures;
    }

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
                // Only A* delegates a base-rank link. Dijkstra stays at rank zero.
                const bool delegated = first && second && !std::is_same<Router, RouterDijkstra>::value;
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
        return failures + checkApproaches<Router>(name, start, end, link, upperStart);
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
    bc.addRoutingProbability(true, {car, 5}, 0.25);

    RoutingNode start(&ab, true), end(&bc, true);
    start.setLowestNode(&start);
    end.setLowestNode(&end);
    start.setProperty();
    end.setProperty();
    RoutingLink link(&b, &start, &end);
    link.setLinkType(RoutingLink::RoutingLinkType::FLAT);
    link.setProperty();

    RoutingNode upperStart(&ab, true), upperEnd(&bc, true);
    upperStart.setLowestNode(&start);
    upperEnd.setLowestNode(&end);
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

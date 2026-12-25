#include "charging_fixture.hpp"
#include "../RouterDijkstra.hpp"
#include "../RoutingLink.hpp"
#include "../Section.hpp"

namespace
{
    using charging_test::Checks;

    struct Probe : RouterDijkstra
    {
        mutable int traversals = 0;

        bool _canExpandHorizontally(
            const RoutingNode* node, const RoutingLink* link) const override
        {
            ++traversals;
            return RouterDijkstra::_canExpandHorizontally(node, link);
        }

        void route(Checks& check, RoutingNode* start, RoutingNode* goal,
                   const std::string& expected, double seconds)
        {
            _startNode = start;
            _goalNodes = {goal};
            traversals = 0;
            std::vector<RoutingNode*> path;
            const double total = _search(path);
            std::string ids;
            for (const auto* node : path)
            {
                ids += node->id();
            }
            check.expect(ids == expected, "wrong Dijkstra path");
            // Common final section adds 100 m × 0.03 s/m.
            check.near(total, expected.empty() ? DBL_MAX : seconds + 3, "path cost");
        }

        void decreases(Checks& check)
        {
            PriorityQueue queue;
            NodeStatusDijkstra nodes[4];
            auto visit = [&](int i, double cost) {
                _visitNode(&nodes[i], nullptr, "-1", cost, queue);
            };
            for (int i = 0; i < 4; ++i)
            {
                nodes[i].setLabel(NodeStatusBase::NodeLabel::UNREACHED);
                visit(i, 10 * (i + 1));
            }
            visit(1, 5);
            check.expect(queue.pop() == &nodes[1], "decrease 20 to 5 must precede 10");
            visit(2, 15);
            visit(2, 4);
            visit(3, 4);
            visit(2, 4);
            check.expect(queue.pop() == &nodes[2], "equal cost lost FIFO order");
            check.expect(queue.pop() == &nodes[3], "second tie lost");
            check.expect(queue.pop() == &nodes[0], "original minimum lost");
            // Keep nodes labeled so a label check alone cannot hide stale entries.
            check.expect(!queue.pop(), "stale candidate survived");
        }
    };

    void paths(Checks& check, Section& road, bool expanded)
    {
        RoutingNetwork net;
        auto make = [&](const char* id) {
            auto* n = new RoutingNode(&road, true);
            n->setId(id);
            n->setLowestNode(n);
            n->setProperty();
            net.addNode(n);
            return n;
        };
        auto edge = [&](RoutingNode* from, RoutingNode* to, double seconds) {
            auto* link = new RoutingLink(nullptr, from, to);
            link->setLinkType(RoutingLink::RoutingLinkType::FLAT);
            link->renewTimeCost(seconds);
            from->addOutLink(link);
            to->addInLink(link);
            net.addLink(link);
        };
        auto* s = make("S");
        auto* a = make("A");
        auto* b = make("B");
        if (expanded)
        {
            // In this order a mutable heap key can settle A before B.
            auto* c = make("C");
            edge(s, c, 1);
            edge(s, a, 10);
            edge(s, make("D"), 30);
            edge(s, b, 20);
            edge(s, make("E"), 40);
            edge(c, b, 4);
        }
        else
        {
            edge(s, a, 10);
            edge(s, b, 1);
        }
        edge(b, a, 1);
        RandomNumberGenerator rng;
        rng.reset();
        const VehicleType type(VehicleCategory::PASSENGER, 1);
        const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {0, 1};
        Probe router;
        router.initialize(&net);
        router.setInUseOn();
        router.setWeights(weights);
        router.setVehicleType(&type);
        router.setRandomNumberGenerator(&rng);
        router.route(check, a, a, "A", 0);
        router.route(check, a, s, "", DBL_MAX);
        router.route(check, b, a, "BA", 1);
        for (int repeat = 0; repeat < 2; ++repeat)
        {
            router.route(check, s, a, expanded ? "SCBA" : "SBA", expanded ? 6 : 2);
            check.expect(router.traversals == (expanded ? 7 : 3),
                         "stale candidate reached traversal checks");
        }
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    Checks check;
    using Point = amu::geometry::AmuPoint;
    Intersection a("000001", "11", nullptr), b("000002", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(nullptr);
    a.setCenter(Point(0, 0, 0));
    b.setCenter(Point(100, 0, 0));
    a.setNext(&b);
    b.setNext(&a);
    Section road("000001000002", &a, &b, nullptr);
    road.setCenter(Point(50, 0, 0));
    road.addVertex(Point(0, -3, 0));
    road.addVertex(Point(0, 3, 0));
    road.addVertex(Point(100, 3, 0));
    road.addVertex(Point(100, -3, 0));
    road.calcLength();
    road.setLinkFlowRecord(false, nullptr);
    road.setLinkFlowRecord(true, nullptr);
    Probe().decreases(check);
    paths(check, road, false);
    paths(check, road, true);
    return check.failures == 0 ? 0 : 1;
}

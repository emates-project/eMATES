#include "charging_fixture.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RoutingLink.hpp"
#include "../Section.hpp"

namespace
{
    using charging_test::Checks;
    using Label = RouterBase::NodeStatusBase::NodeLabel;
    using Status = RouterAStarHierarchy::NodeStatusAStarHierarchy;

    template <class Router>
    struct Probe : Router
    {
        using Queue = typename Router::PriorityQueue;
        using Router::_snodes;
        using Router::_resetRouting;
        using Router::_visitNode;
    };

    template <class Router>
    void decreases(Checks& check)
    {
        Probe<Router> router;
        typename Probe<Router>::Queue queue;
        Status nodes[4];
        auto visit = [&](int i, double cost, double estimate) {
            router._visitNode(&nodes[i], nullptr, "-1", 0, 0, cost, estimate, queue);
        };
        for (int i = 0; i < 4; ++i)
        {
            nodes[i].setId(std::to_string(i));
            nodes[i].setLowerId("-1");
            nodes[i].setUpperId("-1");
            nodes[i].setLabel(Label::UNREACHED);
            visit(i, 10 * (i + 1), 10 * (i + 1));
        }
        visit(1, 5, 5);
        check.expect(queue.pop() == &nodes[1] && nodes[1].estimatedCost() == 5,
                     "decrease 20 to 5 must precede 10");

        visit(2, 15, 15);
        visit(2, 4, 4);
        visit(3, 4, 4);
        // A lower g can have the same f. Only the latest insertion counts.
        visit(2, 3, 4);
        visit(3, 4, 4); // equal g must not replace the existing ticket
        check.expect(queue.pop() == &nodes[3], "ties must respect insertion order");
        check.expect(queue.pop() == &nodes[2] && nodes[2].cost() == 3,
                     "repeated improvement lost");
        check.expect(queue.pop() == &nodes[0], "queued 10 was displaced");
        // Leave all nodes LABELED so a label check alone cannot hide stale entries.
        check.expect(!queue.pop(), "an obsolete entry would expand a node twice");
    }

    void delegation(Checks& check)
    {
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
        RoutingNode source(&road, false), upper(&road, true), lower(&road, true);
        source.setNetworkRank(1);
        upper.setNetworkRank(1);
        lower.setUpperNode(&upper);
        upper.setLowerNode(&lower);
        RoutingLink across(nullptr, &source, &upper), down(nullptr, &upper, &lower);
        upper.setDownwardLink(&down);

        Probe<RouterAStarHierarchy> router;
        Probe<RouterAStarHierarchy>::Queue queue;
        for (auto* node : {&source, &upper, &lower})
        {
            auto* status = new Status(node); // owned by the router
            status->setLowerId(node == &upper ? lower.id() : "-1");
            router._snodes[node->id()] = status;
        }
        auto* low = router._snodes.at(lower.id());
        auto* high = router._snodes.at(upper.id());
        router._visitNode(low, nullptr, "-1", 0, 0, 40, 40, queue);
        router._visitNode(high, &across, source.id(), 0, 0, 5, 5, queue);
        check.expect(low->label() == Label::UPPERLABELED && queue.pop() == high,
                     "the upper node must take over");
        check.expect(!queue.pop(), "a delegated lower entry remained active");
        router._visitNode(low, &down, upper.id(), 0, 0, 5, 5, queue);
        check.expect(queue.pop() == low && low->prevId() == upper.id() && !queue.pop(),
                     "downward link must reactivate the lower node once");
        router._resetRouting();
        check.expect(low->label() == Label::UNREACHED && low->prevId() == "-1"
                         && low->cost() == DBL_MAX && high->label() == Label::UNREACHED,
                     "delegated and reactivated states must reset");
        // Propagation alone must also be tracked when no downward expansion follows.
        router._visitNode(high, &across, source.id(), 0, 0, 5, 5, queue);
        check.expect(low->label() == Label::UPPERLABELED && queue.pop() == high,
                     "unreached lower state must inherit the upper label");
        router._resetRouting();
        check.expect(low->label() == Label::UNREACHED && high->label() == Label::UNREACHED,
                     "a propagation-only state survived the next search");
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    Checks check;
    decreases<RouterAStar>(check);
    decreases<RouterAStarHierarchy>(check);
    delegation(check);
    return check.failures == 0 ? 0 : 1;
}

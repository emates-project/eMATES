#include "charging_fixture.hpp"
#include "../Border.hpp"
#include "../io/SectionBuilder.hpp"
#include <memory>
#include <set>

namespace
{
    using amu::geometry::AmuPoint;
    using charging_test::Checks;

    // Put the selected connector on y=0 so the straight connector distance
    // is exact, independent of the intersection centers and traffic side.
    void addBorder(Intersection& node, double x, double step, int index)
    {
        int in = node.numIn(0), out = node.numOut(0);
#ifdef RIGHT_HAND_TRAFFIC
        index = index < in ? out + index : index - in;
#endif
        double y = -(index + 0.5) * step;
        AmuPoint begin(x, y, 0), end(x, y + step * (in + out), 0);
        node.addVertex(begin);
        node.addVertex(end);
        auto* border = new Border(begin, end, 0);
        border->createConnectors(in, out);
        node.addBorder(border, 0);
    }

    void checkBranches(Checks& check, bool reverse, int inputs, int outputs,
                       double length, bool internal)
    {
        // One unbranched lane in the opposite direction.
        std::string origin = "1" + std::to_string(inputs);
        std::string destination = std::to_string(outputs) + "1";
        Intersection a("000001", reverse ? destination : origin, nullptr);
        Intersection b("000002", reverse ? origin : destination, nullptr);
        a.setRDTable(nullptr);
        b.setRDTable(nullptr);
        a.setNext(&b);
        b.setNext(&a);
        a.setCenter(AmuPoint(-2, 0, 0));
        b.setCenter(AmuPoint(length + 2, 0, 0));
#ifdef RIGHT_HAND_TRAFFIC
        const int center = 1;
#else
        const int center = outputs == 2 ? 0 : 1;
#endif
        addBorder(a, 0, 4, reverse ? center : inputs);
        addBorder(b, length, -4, reverse ? inputs : center);
        const Border* from = (reverse ? b : a).border(0);
        const Border* to = (reverse ? a : b).border(0);
        check.near(from->connector(inputs)->point().distance(
                       to->connector(center)->point()), length, "fixture length");

        SectionBuilder builder(nullptr);
        std::unique_ptr<Section> road(
            builder.build("000001000002", &a, &b, nullptr));
        if (!builder.createInternalStructure() || !builder.setLaneConnection())
        {
            check.expect(false, "build and connect section");
            return;
        }
        const int trunks = internal ? inputs : 0;
        check.expect(road->numInternalConnectors() == trunks, "split count");
        check.expect(road->lanes().size() == size_t(outputs + trunks + 1),
                     "one segment per trunk, exit and reverse lane");
        for (const auto& entry : road->lanes())
        {
            double metres = entry.second->length();
            check.expect(std::isfinite(metres) && metres > 0, "positive length");
        }

        std::set<const Connector*> reached;
        for (int i = 0; i < inputs; ++i)
        {
            auto lanes = road->lanesFromConnector(from->connector(inputs - i));
            if (internal)
            {
                check.expect(lanes.size() == 1, "single shared trunk");
                if (lanes.size() != 1) continue;
                const Lane* trunk = lanes.front();
                check.near(trunk->length(), length - 30, "trunk length");
                const Lane* through = trunk->nextStraightLane();
                check.expect(through && through->endConnector()
                                 == to->connector(center + i), "straight exit");
                lanes = trunk->nextLanes();
            }
            check.expect(lanes.size() == size_t(outputs / inputs),
                         "number of exits from each input");
            for (const Lane* lane : lanes)
                check.expect(reached.insert(lane->endConnector()).second,
                             "unique path to each exit");
        }
        for (int i = 0; i < outputs; ++i)
            check.expect(reached.count(to->connector(i)), "reachable exit");
        auto opposite = road->lanesFromConnector(to->connector(outputs));
        check.expect(opposite.size() == 1
                         && opposite.front()->endConnector() == from->connector(0),
                     "unchanged reverse connection");
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    app.getGVManager().resetNumeric("RIGHT_TURN_LANE_LENGTH", 30.0);
    Checks check;
    for (bool reverse : {false, true})
    {
        checkBranches(check, reverse, 1, 3, 100, true);
        checkBranches(check, reverse, 1, 3, 15, false);
        checkBranches(check, reverse, 2, 4, 100, true);
        checkBranches(check, reverse, 1, 2, 29.999, false);
        checkBranches(check, reverse, 1, 2, 30, false);
        checkBranches(check, reverse, 1, 2, 30 + 1e-9, false);
        checkBranches(check, reverse, 1, 2, 30.001, true);
    }
    return check.failures ? 1 : 0;
}

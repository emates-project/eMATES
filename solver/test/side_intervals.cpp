#include "charging_fixture.hpp"
#include "../LaneInSection.hpp"
#include "../Section.hpp"
#include <algorithm>
#include <array>
#include <limits>

int main()
{
    using namespace amu::geometry;
    using Interval = amu::math::AmuInterval;
    using LP = LanePosition;
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    Intersection a("000001", "11", nullptr), b("000002", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(nullptr);
    a.setNext(&b);
    b.setNext(&a);
    Section road("000001000002", &a, &b, nullptr);
    Connector begin(0, AmuPoint(0, 0, 0)), end(1, AmuPoint(6, 0, 0));
    const Interval point(2, 2);
    check.expect(!(point < point) && point == point, "zero-length key is reflexive");
    check.expect(Interval(0, 2) < Interval(1, 4) && Interval(0, 2) < Interval(0, 3)
                 && Interval(1, 4) > Interval(0, 2), "lexicographic bounds");

    for (const auto side : {LP::Left, LP::Right})
    {
        const double y = side == LP::Left ? 3 : -3;
        Connector far0(2, AmuPoint(0, 2*y, 0)), far1(3, AmuPoint(6, 2*y, 0));
        Connector near0(4, AmuPoint(0, y, 0)), near1(5, AmuPoint(6, y, 0));
        LaneInSection first("00000202", &far0, &far1,
            new AmuLineSegment(far0.point(), far1.point()), &road);
        LaneInSection middle("00000303", &near0, &near1,
            new AmuLineSegment(near0.point(), near1.point()), &road);
        LaneInSection last("00000404", &far0, &far1,
            new AmuLineSegment(far0.point(), far1.point()), &road);
        const Lane* lanes[] = {&first, &middle, &last};
        const Interval keys[] = {{0, 2}, {1, 4}, {3, 5}};
        std::array<int, 3> order {{0, 1, 2}};
        do
        {
            LaneInSection lane("00000101", &begin, &end,
                new AmuLineSegment(begin.point(), end.point()), &road);
            std::map<Interval, int> sorted;
            for (int i : order)
            {
                sorted.emplace(keys[i], i);
                lane.addSideLane(keys[i], lanes[i], side);
            }
            lane.addSideLane(keys[0], lanes[0], side);
            lane.addSideLane(point, &first, side);
            lane.addSideLane({4, 2}, &first, side);
            lane.addSideLane({0, std::numeric_limits<double>::infinity()}, &first, side);
            check.expect(sorted.size() == 3 && lane.sideLanes(side).size() == 3,
                         "retain overlapping neighbors once");
            auto expect = [&](double x, const Lane* expected) {
                const Lane* found = nullptr;
                double projected = -1;
                lane.getSideLaneDistance(x, side, &found, &projected);
                check.expect(found == expected && lane.sideLane(side, x) == expected,
                             "projected neighbor and routing agree");
                if (expected) check.near(projected, x, "position on parallel lane");
            };
            expect(0.5, &first);
            expect(1.5, &middle);
            expect(2, &middle);
            expect(3.5, &middle);
            expect(4, &last);
            expect(5, nullptr);
            // Equal extents and equal lateral distance use the smaller lane ID.
            for (int i : order)
                if (i != 1) lane.addSideLane({5, 6}, lanes[i], side);
            check.expect(lane.sideLanes(side).size() == 5, "equal ranges retained");
            expect(5, &first);
            expect(5.5, &first);
            expect(6, nullptr);
        } while (std::next_permutation(order.begin(), order.end()));
    }
    return check.failures ? 1 : 0;
}

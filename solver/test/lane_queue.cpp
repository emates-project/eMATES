#include "charging_fixture.hpp"
#include "../LaneInIntersection.hpp"
#include "../LaneInSection.hpp"
#include "../LaneQueue.hpp"
#include "../Section.hpp"

namespace
{
    struct Car : VehicleEV
    {
        Car(const char* id, Lane& lane, double x)
        {
            setId(id);
            _location.setLane(&lane);
            _body->setBodyLength(4);
            move(x);
            lane.agents().push_back(this);
        }

        void move(double x, double mps = 0)
        {
            _location.setDistance(x);
            _behavior.setVelocity(mps / 1000.);
        }

        void turnTo(const Lane* lane) { _location.setNextLane(lane); }
    };
}

int main()
{
    using namespace amu::geometry;
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    Intersection a("000001", "11", nullptr), b("000002", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(nullptr);
    a.setNext(&b);
    b.setNext(&a);
    Section road("000001000002", &a, &b, nullptr);
    Connector prev(0, AmuPoint(-20, 0, 0)), start(1, AmuPoint(0, 0, 0)),
        end(2, AmuPoint(30, 0, 0));
    LaneInIntersection junction("00000100", &prev, &start,
        new AmuLineSegment(prev.point(), start.point()), &a);
    LaneInSection lane("00000101", &start, &end,
        new AmuLineSegment(start.point(), end.point()), &road);
    LaneInSection side("00000202", &start, &end,
        new AmuLineSegment(start.point(), end.point()), &road);
    lane.addPreviousLane(&junction);
    Car upstream("000001", junction, 17), tail("000002", lane, 3),
        middle("000003", lane, 9), lead("000004", lane, 15),
        site("000005", lane, 21), free("000006", side, 2);
    site.setWaiting(true);
    free.move(2, 5);
    upstream.turnTo(&lane);
    LaneQueue queue, adjacent;
    const auto& w = queue.window();
    for (int i = 0; i < 9; ++i)
    {
        queue.sample(lane, 100);
        adjacent.sample(side, 100);
    }
    check.expect(!w.count && !w.queuedMs, "below one second");
    queue.sample(lane, 100);
    adjacent.sample(side, 100);
    check.expect(w.valid && w.count == 3 && w.maxCount == 3, "exclude on-site wait");
    check.near(w.head, 17, "front bumper [m]");
    check.near(w.tail, 1, "tail bumper [m]");
    check.near(w.length(), 16, "3 vehicles and 2 gaps [m]");
    check.expect(!adjacent.window().count, "adjacent moving lane");
    check.expect(w.queuedMs == 100 && w.blockedMs == 100, "occupied junction");
    queue.resetWindow();
    site.setWaiting(false);
    site.setChargingInCS(true);
    upstream.turnTo(&side);
    queue.sample(lane, 100);
    check.expect(w.count == 3, "exclude charging EV");
    check.expect(w.queuedMs == 100 && !w.blockedMs, "split window and exclude other movement");
    middle.move(9, 1);
    queue.sample(lane, 100);
    check.expect(w.count == 1 && w.head == 17, "moving vehicle splits queue");
    tail.move(3, 1);
    lead.move(15, 1);
    queue.sample(lane, 100);
    check.expect(!w.count && !w.length() && w.queuedMs == 200, "queue cleared");
    check.near(w.maxLength, 16, "peak retained until window ends");

    queue.resetWindow();
    tail.move(3);
    middle.move(6);
    queue.sample(lane, 100);
    check.expect(!w.valid && w.excludedMs == 100 && !w.boundaryExcludedMs, "overlapping pair");
    tail.move(1);
    middle.move(4);
    queue.sample(lane, 100);
    check.expect(!w.valid && w.excludedSteps == 2 && w.excludedMs == 200
                 && w.boundaryExcludedMs == 100 && !w.blockedMs, "boundary overlap");
    middle.move(10);
    for (int i = 0; i < 10; ++i) queue.sample(lane, 100);
    check.expect(w.valid && w.count == 2 && w.blockedMs > 0, "rear over junction border");
    middle.move(11);
    queue.sample(lane, 100);
    check.expect(w.count == 1, "gap larger than five metres");
    upstream.turnTo(&lane);
    queue.sample(lane, 100);
    check.expect(w.valid, "touching vehicles on either side of boundary");
    upstream.move(18);
    queue.sample(lane, 100);
    check.expect(!w.valid && w.boundaryExcludedMs == 200, "overlap across two lanes");
    return check.failures != 0;
}

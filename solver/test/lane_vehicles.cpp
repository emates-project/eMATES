#include "charging_fixture.hpp"
#include "../Border.hpp"
#include "../LaneInIntersection.hpp"
#include "../VirtualLeader.hpp"

namespace
{
    // Use real Vehicle and VehicleEV objects so exact-type checks regress.
    void place(Vehicle& car, Intersection& junction, Lane& lane, double distance)
    {
        auto& loc = *const_cast<VehicleLocation*>(car.location());
        loc.setIntersection(&junction);
        loc.setLane(&lane);
        loc.setDistance(distance);
        auto& route = *const_cast<VehicleLocalRoute*>(car.localRoute());
        route.addLanesInIntersection(&lane);
        route.setTurning(RD::STRAIGHT);
    }

    struct Marker : ObjectInLane
    {
        explicit Marker(double d) : position(d) {}
        double position;
        const std::string name = "marker";
        const std::string& id() const override { return name; }
        double distance() const override { return position; }
        double distanceFromInflowBorder() const override { return position; }
        double bodyLength() const override { return 0; }
        double bodyWidth() const override { return 0; }
        double bodyHeight() const override { return 0; }
        double velocity() const override { return 0; }
        double accel() const override { return 0; }
        const amu::math::AmuVector directionVector() const override
        {
            return amu::math::AmuVector(0, 1, 0);
        }
    };

    struct CrossingSearch : VehiclePerceiver
    {
        using VehiclePerceiver::_searchPreferentialAgentInIntersection;
        using VehiclePerceiver::_searchFrontAgent;
    };

    struct TurningCar : Vehicle
    {
        void follow()
        {
            _scene.clear();
            CrossingSearch search;
            search.setVehicle(this, &_behavior, _body.get(), &_decision,
                              &_globalRoute, &_localRoute, &_location, &_scene);
            search._searchFrontAgent(1.);
        }

        void observe(Intersection& junction, Intersection& entry, Lane& lane)
        {
            place(*this, junction, lane, 10);
            _location.setPrevIntersection(&entry);
            _localRoute.setTurning(RD::RIGHT);
            CrossingSearch search;
            search.setVehicle(this, &_behavior, _body.get(), &_decision,
                              &_globalRoute, &_localRoute, &_location, &_scene);
            search._searchPreferentialAgentInIntersection();
        }
    };
}

int main()
{
    using namespace amu::geometry;
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    Intersection junction("000001", "1111", nullptr);
    Intersection west("000002", "11", nullptr), south("000003", "11", nullptr);
    for (auto* inter : {&junction, &west, &south}) inter->setRDTable(nullptr);
    junction.setNext(&west);
    junction.setNext(&south);
    const AmuPoint nw(0, 100, 0), sw(0, 0, 0), se(100, 0, 0), ne(100, 100, 0);
    for (auto p : {nw, sw, se, ne}) junction.addVertex(p);
    auto* left = new Border(nw, sw, 0);
    auto* bottom = new Border(sw, se, 0);
    left->createConnectors(1, 0);
    bottom->createConnectors(1, 0);
    junction.addBorder(left, 0);
    junction.addBorder(bottom, 1);
    Connector east(100, AmuPoint(100, 50, 0)), north(101, AmuPoint(50, 100, 0));
    const auto* from = left->connector(0);
    const auto* start = bottom->connector(0);
    LaneInIntersection own("00000201", from, &east,
                           new AmuLineSegment(from->point(), east.point()), &junction);
    LaneInIntersection lane("01000301", start, &north,
                            new AmuLineSegment(start->point(), north.point()), &junction);
    own.addCollisionLanesInIntersection(&lane);

    Vehicle a, b, conventional;
    VehicleEV ev;
    a.setId("A");
    b.setId("B");
    ev.setId("EV");
    place(a, junction, lane, 10);
    place(b, junction, lane, 30);
    place(conventional, junction, lane, 20);
    place(ev, junction, lane, 20);
    Marker before(15), after(25);
    {
        // 再登録がないと旧車列は消える。流入だけの車線も処理対象に戻る。
        // Clear stale occupants and reactivate a lane with arrivals alone.
        Intersection node("000004", "11", nullptr);
        node.setRDTable(nullptr);
        auto* queue = new LaneInIntersection("01000301", start, &north,
            new AmuLineSegment(start->point(), north.point()), &node);
        node.addLane(queue);
        node.renewAgentOrder();
        check.expect(!node.isUsed() && queue->agents().empty(), "empty lane");
        queue->putAgent(&after);
        queue->registerAgentToAdd(&before);
        node.renewAgentOrder();
        check.expect(node.isUsed() && queue->agents().size() == 2
                     && queue->tailAgent() == &before && queue->headAgent() == &after,
                     "order existing and entering occupants");
        node.renewAgentOrder();
        check.expect(!node.isUsed() && queue->agents().empty(), "forget stale occupants");
        queue->registerAgentToAdd(&after);
        node.renewAgentOrder();
        check.expect(node.isUsed() && queue->agents().size() == 1
                     && queue->headAgent() == &after, "arrival reactivates lane");
        queue->putAgent(&after);
        node.renewAgentOrder();
        check.expect(node.isUsed() && queue->agents().size() == 1
                     && queue->headAgent() == &after, "retain a registered occupant once");
        node.renewAgentOrder();
        check.expect(!node.isUsed() && queue->agents().empty(), "last occupant leaves");
    }
    for (Vehicle* middle : {&conventional, static_cast<Vehicle*>(&ev)})
    {
        for (bool mixed : {false, true})
        {
            lane.agents() = {&a, middle, &b};
            if (mixed) lane.agents() = {&a, &before, middle, &after, &b};
            check.expect(lane.frontVehicle(&a) == middle
                         && lane.followingVehicle(&b) == middle, "nearest by object");
            check.expect(lane.frontVehicle(11.) == middle
                         && lane.followingVehicle(29.) == middle, "nearest by position");
            check.expect(lane.frontVehicle(20.) == middle
                         && lane.followingVehicle(20.) == &a, "position boundary");
            check.expect(lane.tailVehicle() == &a && lane.frontVehicle(middle) == &b
                         && !lane.frontVehicle(&b), "downstream traversal");
            check.expect(lane.headVehicle() == &b && lane.followingVehicle(middle) == &a
                         && !lane.followingVehicle(&a), "upstream traversal");
        }
    }

    // Strict collision checks must see the EV between A and B. The fast
    // path intentionally checks only A at the tail of the conflicting lane.
    for (bool strict : {false, true})
    {
        app.getGVManager().resetFlag("STRICT_COLLISION_CHECK", strict);
        TurningCar subject;
        subject.observe(junction, west, own);
        const auto& leaders = subject.scene()->leaders();
        check.expect(leaders.size() == (strict ? 3u : 1u)
                     && leaders.front()->annotation() == "Vehicle ID:A"
                     && (!strict || (leaders[1]->annotation() == "Vehicle ID:EV"
                                     && leaders[2]->annotation() == "Vehicle ID:B")),
                     "crossing vehicle order");
    }
    lane.agents() = {&before, &after};
    check.expect(!lane.headVehicle() && !lane.tailVehicle()
                 && !lane.frontVehicle(0.) && !lane.followingVehicle(100.)
                 && !lane.frontVehicle(&a) && !lane.followingVehicle(&b),
                 "no vehicles or absent origins");
    // Off-road queue entries retain the connector and their residual
    // positions. Neither a waiter nor an active port hides the next car.
    charging_test::FastPorts ports;
    ports.fill();
    ports.enqueue();
    LaneInIntersection stationLane("00000201", from, &east,
        new AmuLineSegment(from->point(), east.point()), &ports.station);
    TurningCar passing;
    Vehicle ahead;
    ahead.setId("road");
    ports.waiter.setId("queued");
    place(passing, ports.station, stationLane, 10);
    place(ports.waiter, ports.station, stationLane, 11);
    place(ports.first, ports.station, stationLane, 12);
    place(ahead, ports.station, stationLane, 30);
    stationLane.agents() = {&passing, &ports.waiter, &ports.first, &ahead};
    passing.follow();
    const auto& seen = passing.scene()->leaders();
    check.expect(seen.size() == 1 && seen[0]->annotation() == "Vehicle ID:road",
                 "follow the vehicle beyond the parked EVs");
    stationLane.agents().pop_back();
    passing.follow();
    check.expect(seen.empty(), "parked EVs leave the through lane open");
    ports.waiter.setWaiting(false);
    passing.follow();
    check.expect(seen.size() == 1 && seen[0]->annotation() == "Vehicle ID:queued",
                 "a moving EV is a physical leader again");
    return check.failures ? 1 : 0;
}

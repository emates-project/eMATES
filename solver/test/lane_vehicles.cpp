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
    };

    struct TurningCar : Vehicle
    {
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
    return check.failures ? 1 : 0;
}

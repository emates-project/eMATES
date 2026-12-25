#include "charging_fixture.hpp"
#include "../LaneInSection.hpp"
#include "../LinkFlowRecord.hpp"
#include "../Section.hpp"
#include <cfenv>

namespace
{
    struct Car : Vehicle
    {
        Car(const char* id, ulint entry)
        {
            setId(id);
            _location.setSectionInflowTime(entry);
            _location.setDistanceFromInflowBorder(0);
        }
    };
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    auto& clock = app.getTimeManager();
    using namespace amu::geometry;
    Intersection a("000001", "11", nullptr), b("000002", "1111", nullptr),
        c("000003", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(nullptr);
    c.setRDTable(nullptr);
    a.setNext(&b);
    b.setNext(&a);
    b.setNext(&c);
    Connector from(0, AmuPoint(0, 0, 0)), to(1, AmuPoint(100, 0, 0));
    Section road("000001000002", &a, &b, nullptr);
    road.addVertex(AmuPoint(0, -3, 0));
    road.addVertex(AmuPoint(0, 3, 0));
    road.addVertex(AmuPoint(100, 3, 0));
    road.addVertex(AmuPoint(100, -3, 0));
    road.calcLength();
    auto* lane = new LaneInSection("00000101", &from, &to,
                                   new AmuLineSegment(from.point(), to.point()), &road);
    road.addLane(lane);
    road.setSpeedLimit(true, 36);
    auto& flow = *b.linkFlowRecord(0);
    flow.setDirection(0);
    flow.setSection(&road);

    auto measure = [&]() {
        std::feclearexcept(FE_ALL_EXCEPT);
        flow.calcMacroQuantities();
        check.expect(!std::fetestexcept(FE_INVALID | FE_DIVBYZERO),
                     "invalid operation or division by zero");
        flow.reset();
        flow.recordPositionsInSection();
    };
    clock.setTime(0);
    measure();
    check.near(flow.densityInSection(), 0, "empty initial interval");
    check.near(flow.meanVelocityInSection(), 0.01, "unobserved speed [m/ms]");
    check.near(flow.estimatedTravelTime(1), 10000, "initial free flow [ms]");

    // Both cars stay still. Count their combined occupancy but only one delay.
    Car first("000001", 200), second("000002", 500);
    lane->agents().push_back(&first);
    lane->agents().push_back(&second);
    clock.setTime(1000);
    measure();
    check.near(flow.volumeInSection(), 0, "stationary flow");
    check.near(flow.meanVelocityInSection(), 0, "stationary speed");
    check.near(flow.densityInSection(), 0.013, "1300 veh ms / 100000 m ms");
    check.near(flow.estimatedTravelTimeInSection(), 10800, "800 ms stopped");
    check.near(flow.estimatedTravelTime(0), 10800, "no turning vehicles");

    // Both leave after crossing 100 m in the 12 s window, taking the same turn.
    clock.setTime(12900);
    flow.recordOutflowFromSection(&first);
    flow.recordOutflowFromSection(&second);
    lane->clearAgents();
    clock.setTime(13000);
    flow.recordOutflowFromIntersection(&first, 1);
    flow.recordOutflowFromIntersection(&second, 1);
    measure();
    check.near(flow.densityInSection(), 0.02, "resumed density");
    check.near(flow.estimatedTravelTimeInSection(), 12000, "resumed section time");
    check.near(flow.estimatedTravelTime(0), 12000, "unobserved movement");
    // Mean of 12800 and 12500 ms minus previous section estimate of 10800 ms.
    check.near(flow.estimatedTravelTime(1), 13850, "observed turn delay");

    clock.setTime(14000);
    measure();
    check.near(flow.densityInSection(), 0, "empty after outflow");
    check.near(flow.estimatedTravelTime(1), 10000, "no stale turn delay");
    road.setSpeedLimit(true, 0);
    clock.setTime(15000);
    measure();
    check.near(flow.estimatedTravelTime(1), 10000, "zero limit retains last estimate");
    return check.failures == 0 ? 0 : 1;
}

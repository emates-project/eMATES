#include "charging_fixture.hpp"
#include "../LaneInIntersection.hpp"
#include "../LaneInSection.hpp"
#include "../LinkFlowRecord.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include <cfenv>
#include <string>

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

        void progress(double metres)
        {
            _location.setDistanceFromInflowBorder(metres);
        }

        void advanceMetre()
        {
            _behavior.setVelocity(1. / AppMates::getTimeManager().unit());
            _decision.setDecidedAccel(0);
            act();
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
    app.getGVManager().resetFlag("FLAG_USE_EV_LINK_ENERGY", true);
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

    // The first 60 J stay with the EV while it waits across the observation boundary.
    const VehicleType type("8-1");
    const EVLinkEnergy::Key section{type, EVLinkEnergy::SectionKey};
    EVLinkEnergy::Totals leg;
    leg.netJ = 60;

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
    const auto& energy = flow.energy();
    check.expect(!energy.at(1000, section).count, "no outflow is not measured zero");
    leg.netJ += 40;
    flow.completeEnergyLeg(type, EVLinkEnergy::SectionKey, leg);
    leg.netJ = 20;
    flow.completeEnergyLeg(type, 1, leg);
    leg.netJ = -10;
    flow.completeEnergyLeg(type, 0, leg);
    leg.netJ = 10;
    flow.completeEnergyLeg(type, 0, leg);
    flow.completeEnergyLeg(VehicleType("8-2"), EVLinkEnergy::SectionKey, leg);
    check.expect(!energy.at(13000, section).count, "pending records are invisible");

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
    const auto approach = energy.at(13000, section);
    const auto turn = energy.at(13000, {type, flow.movement(1)});
    const auto other = energy.at(13000, {type, flow.movement(0)});
    check.expect(approach.count == 1 && turn.count == 1, "one leg of each kind");
    check.near(approach.meanJ + turn.meanJ, 120, "100 J section plus 20 J movement");
    check.expect(other.count == 2, "separate movement, measured zero");
    check.near(other.meanJ, 0, "signed recovery preserved");
    check.near(other.varianceJ2(), 100, "population variance");
    check.expect(!energy.at(12999, section).count, "do not leak the next observation");

    clock.setTime(14000);
    measure();
    check.near(flow.densityInSection(), 0, "empty after outflow");
    check.near(flow.estimatedTravelTime(1), 10000, "no stale turn delay");
    check.expect(!energy.at(14000, section).count, "no stale energy after empty window");
    check.near(energy.at(13000, section).meanJ, 100, "historical query stays stable");
    using Basis = EVLinkEnergy::Estimate::Basis;
    const auto cold = energy.estimate(999, section, 3, 160);
    const auto sparse = energy.estimate(13000, section, 3, 160);
    const auto dense = energy.estimate(13000, section, 1, 160);
    const auto zero = energy.estimate(13000, {type, 0}, 2, 160);
    const auto absent = energy.estimate(14000, section, 3, 160);
    check.expect(cold.basis == Basis::Physical && cold.samples == 0, "cold start");
    check.expect(sparse.basis == Basis::Blended && sparse.samples == 1, "one of three");
    check.expect(dense.basis == Basis::Observed && dense.samples == 1, "one of one");
    check.near(cold.joules, 160, "physical estimate");
    check.near(sparse.joules, 140, "one third observed");
    check.near(dense.joules, 100, "fully observed");
    check.near(zero.joules, 0, "observed zero remains zero");
    check.near(absent.joules, 160, "missing data falls back to physics");
    check.near(energy.windowAt(1000)->travelMs, 10800, "frozen stop time");
    check.near(energy.windowAt(13000)->travelMs, 12000, "later traversal time");
    check.near(energy.windowAt(14000)->travelMs, 0, "no traffic in current window");
    road.setSpeedLimit(true, 0);
    clock.setTime(15000);
    measure();
    check.near(flow.estimatedTravelTime(1), 10000, "zero limit retains last estimate");

    // A 4 m vehicle starts at 2 m, exactly at the boundary of two windows.
    RoadMap map;
    app.getGVManager().resetFlag("VEHICLE_VELOCITY_HISTORY_RECORD", false);
    road.setSpeedLimit(true, 36);
    // The moving car checks the distance to the downstream intersection.
    Connector exit(2, AmuPoint(110, 0, 0));
    LaneInIntersection downstream("00000102", &to, &exit,
        new AmuLineSegment(to.point(), exit.point()), &b);
    lane->addNextLane(&downstream);
    lane->setNextStraightLane(&downstream);
    Car inserted("000003", clock.time());
    inserted.setRoadMap(&map);
    inserted.addToSection(&map, &road, lane, 2);
    lane->renewAgentOrder();
    check.near(inserted.distanceFromInflowBorder(), 2, "initial center");
    check.near(inserted.location()->tripLength(), 0, "no travel at insertion");
    check.expect(road.numUpAgents(0, 2) == 0 && road.numUpAgents(2, 1) == 1,
                 "start inclusive, end exclusive");
    clock.increment();
    inserted.advanceMetre();
    lane->renewAgentOrder();
    measure();
    check.near(inserted.location()->tripLength(), 1, "movement without placement");
    check.near(inserted.behavior()->aveVelocityInSection(), .01, "section speed");
    check.near(flow.meanVelocityInSection(), .01, "first window excludes placement");
    check.expect(road.numUpAgents(2, 1) == 0 && road.numUpAgents(3, 1) == 1,
                 "next window after motion");
    clock.increment();
    inserted.advanceMetre();
    lane->renewAgentOrder();
    measure();
    check.near(flow.meanVelocityInSection(), .01, "next window uses previous center");
    lane->clearAgents();

    // Entire trip on the link within a single observation window.
    Car through("000004", clock.time());
    through.setRoadMap(&map);
    through.addToSection(&map, &road, lane, 2);
    lane->renewAgentOrder();
    clock.setTime(clock.time() + 9700);
    flow.recordOutflowFromSection(&through);
    lane->clearAgents();
    clock.increment();
    measure();
    check.near(flow.meanVelocityInSection(), .01, "98 m traveled before leaving");
    // ほぼ停止した車の微小な前進で旅行時間を発散させない。
    // Approach a standstill continuously without editing the measured speed.
    for (const double moved : {0., 1.e-9, .001, 1., 50.})
    {
        Car slow("000005", clock.time());
        slow.progress(moved);
        lane->agents().push_back(&slow);
        clock.setTime(clock.time() + 120000);
        measure();
        check.near(flow.estimatedTravelTimeInSection(), 130000, "queue delay [ms]");
        check.near(flow.estimatedTravelTime(1), 130000, "unobserved turn [ms]");
        const auto* sample = energy.windowAt(clock.time());
        check.expect(sample && sample->travelMs == 130000, "EV forecast window [ms]");
        check.expect(std::abs(120000 * flow.meanVelocityInSection() - moved) < 1.e-12,
                     "space mean speed preserves very small movements");
        check.near(flow.volumeInSection() * 12000000, moved, "measured distance [m]");
        check.near(flow.densityInSection(), .01, "density unaffected");
        lane->clearAgents();
        clock.increment();
        measure();
        check.near(flow.estimatedTravelTimeInSection(), 10000, "empty after queue");
    }

    // 120秒の窓をまたいで実際に180秒要した車。最後の1cmだけで全線を推定しない。
    // A real 180 s traversal straddles two windows. Only 1 cm is in the last one.
    Car late("000006", clock.time());
    late.progress(99.99);
    lane->agents().push_back(&late);
    clock.setTime(clock.time() + 120000);
    measure();
    check.near(flow.estimatedTravelTimeInSection(), 120000 * 100 / 99.99,
               "observed slow progress below the bound");
    clock.setTime(clock.time() + 60000 - clock.unit());
    flow.recordOutflowFromSection(&late);
    lane->clearAgents();
    clock.increment();
    measure();
    check.near(flow.estimatedTravelTimeInSection(), 180000, "full completed passage [ms]");
    check.near(flow.estimatedTravelTime(0), 180000, "before intersection exit [ms]");
    check.expect(std::abs(flow.meanVelocityInSection() * 60000 - .01) < 1.e-10,
                 "last centimetre belongs to the new window");

    // 当該窓の流出実績を次の渋滞へ持ち越さない。
    // Do not carry the last completion bound into a new queue.
    Car creeping("000007", clock.time());
    creeping.progress(.001);
    lane->agents().push_back(&creeping);
    clock.setTime(clock.time() + 1000);
    measure();
    check.near(flow.estimatedTravelTimeInSection(), 11009, "fresh queue [ms]");
    lane->clearAgents();

    // 短い窓で観測した通常走行を、停止車用の予測で切り詰めない。
    // One second of motion at 20 km/h implies 18 s, even without a departure.
    int nextId = 8;
    auto forecast = [&](double kmh) {
        Car moving(std::to_string(nextId++).c_str(), clock.time());
        moving.progress(kmh / 3.6);
        lane->agents().push_back(&moving);
        clock.setTime(clock.time() + 1000);
        measure();
        lane->clearAgents();
        return flow.estimatedTravelTimeInSection();
    };
    check.near(forecast(20), 18000, "moving traffic retains observed speed");
    check.near(forecast(10), 36000, "at creep speed");
    check.near(forecast(9.999), 35997.5, "continuous below creep speed");
    check.near(forecast(10.001), 360000 / 10.001, "continuous above creep speed");
    check.near(forecast(0), 11000, "zero speed after a slow window");
    app.getGVManager().resetNumeric("VELOCITY_CREEP", 5);
    check.near(forecast(6), 60000, "configured creep speed");
    app.getGVManager().resetNumeric("VELOCITY_CREEP", 0);
    check.near(forecast(5), 72000, "no positive creep range");
    check.near(forecast(0), 11000, "zero speed with no creep range");
    return check.failures == 0 ? 0 : 1;
}

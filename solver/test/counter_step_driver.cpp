#include "../AppCalc.hpp"
#include "../LaneInIntersection.hpp"
#include "../TimeManager.hpp"
#include "../TrafficCounterComponent.hpp"
#include "charging_fixture.hpp"

namespace
{
    struct TestEV : charging_test::EV
    {
        void start(Lane& from, Lane& to)
        {
            _location.setLane(&from);
            _location.setNextLane(&to);
            _location.setDistance(9);
        }

        void move(double metres)
        {
            _behavior.setVelocity(metres / AppMates::getTimeManager().unit());
            _decision.setDecidedAccel(0);
            act();
            postact();
        }
    };

    // Use exact detector and lane-end coordinates, independent of car-following.
    int checkStops()
    {
        using namespace amu::geometry;
        AppMates app(3600000);
        charging_test::initialize(app);
        app.getGVManager().resetFlag("VEHICLE_VELOCITY_HISTORY_RECORD", false);
        CSNodeFast junction("000010", "1111", nullptr);
        charging_test::configure(junction, 1, 60);
        LaneInIntersection from("00000001", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(10, 0, 0)), &junction);
        LaneInIntersection to("00000002", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(10, 0, 0), AmuPoint(20, 0, 0)), &junction);
        to.setNextStraightLane(nullptr);
        TrafficCounterComponent before(nullptr), end(nullptr), after(nullptr);
        before.setPosition(&from, 9.5);
        end.setPosition(&from, 10);
        after.setPosition(&to, 0.5);
        from.addTrafficCounter(9.5, &before);
        from.addTrafficCounter(10, &end);
        to.addTrafficCounter(0.5, &after);

        TestEV ev;
        ev.prepare(junction, 50, 40);
        std::vector<const Intersection*> gates {&junction, &junction};
        ev.setInitialGates(gates);
        ev.start(from, to);
        charging_test::Checks check;
        for (int step = 1; step <= 7; ++step)
        {
            app.getTimeManager().increment();
            ev.move(step % 2 ? 0.5 : 0);
            from.renewAgentOrder();
            to.renewAgentOrder();
            check.expect(before.records().size() == 1, "stop on approach detector");
            check.expect(end.records().size() == (step >= 3 ? 1u : 0u), "stop at lane end");
            check.expect(after.records().size() == (step >= 5 ? 1u : 0u), "restart downstream");
        }
        check.near(ev.location()->tripLength(), 2, "travel across boundary");
        return check.failures ? 1 : 0;
    }
}

// Exercise real monitor setup at a non-default step without adding a CLI option.
int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "--check-stops")
    {
        return checkStops();
    }
    AppCalc app;
    app.initialize(argc, argv, 1);
    app.getTimeManager().setUnit(50);
    app.getReadySimulator();
    return app.batchRun();
}

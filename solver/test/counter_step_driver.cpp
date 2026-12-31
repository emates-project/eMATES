#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../LaneInIntersection.hpp"
#include "../LinkFlowMonitor.hpp"
#include "../ObjectManager.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../TrafficCounterComponent.hpp"
#include "charging_fixture.hpp"

namespace
{
    // Run-time switching uses the same flags as the visualizer.
    struct MonitorSwitch : AppCalc
    {
        int run(bool detail)
        {
            auto& monitors = getObjectManager().linkFlowMonitors();
            if (monitors.size() != 1) return 1;
            auto* monitor = monitors.front();
            while (getTimeManager().time() < getGVManager().getMaxTime())
            {
                const auto now = getTimeManager().time();
                if (detail && now == 60000)
                    getGVManager().resetFlag("FLAG_OUTPUT_LINK_FLOW_MONITOR_D", true);
                if (!detail && now == 200000)
                    getGVManager().resetFlag("FLAG_OUTPUT_LINK_FLOW_MONITOR_S", true);
                if (!_simulator->incrementStep() || !monitor->passRecords().empty()
                    || monitor->outputsInCurrentStep())
                {
                    std::cerr << "Link output did not finish at " << getTimeManager().time() << '\n';
                    return 1;
                }
            }
            return 0;
        }
    };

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

    struct TestCar : Vehicle
    {
        void prepare(CSNodeBase& station, double, double)
        {
            _body->setType(VehicleType(VehicleCategory::PASSENGER, 1));
            _location.setIntersection(&station);
        }
    };

    template<class Base>
    struct CrossingCar : Base
    {
        void start(RoadMap& map, Lane& from, Lane& next, double distance)
        {
            this->_location.setRoadMap(&map);
            this->_location.setLane(&from);
            this->_location.setNextLane(&next);
            this->_location.setDistance(distance);
        }

        void drive(double gain)
        {
            this->_behavior.setVelocity(gain / AppMates::getTimeManager().unit());
            this->_decision.setDecidedAccel(0);
            this->act();
        }
    };

    template<class Base>
    void crossing(charging_test::Checks& check, CSNodeFast& junction,
                  double left, double length, double gain, int final, double offset,
                  bool parallel = false)
    {
        using namespace amu::geometry;
        auto& clock = AppMates::getTimeManager();
        RoadMap map;
        LaneInIntersection a("00000001", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(10, 0, 0)), &junction);
        LaneInIntersection b("00000002", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(length, 0, 0)), &junction);
        LaneInIntersection c("00000003", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(10, 0, 0)), &junction);
        a.setNextStraightLane(&b);
        b.setNextStraightLane(&c);
        c.setNextStraightLane(nullptr);
        Lane* lanes[] = {&a, &b, &c};
        TrafficCounterComponent endA(nullptr), endB(nullptr), earlyC(nullptr);
        endA.setPosition(&a, 10);
        endB.setPosition(&b, length);
        earlyC.setPosition(&c, 0.2);
        a.addTrafficCounter(10, &endA);
        b.addTrafficCounter(length, &endB);
        c.addTrafficCounter(0.2, &earlyC);
        CrossingCar<Base> car;
        car.prepare(junction, 50, 40);
        std::vector<const Intersection*> gates {&junction, &junction};
        car.setInitialGates(gates);
        car.start(map, a, b, 10 - left);
        a.putAgent(&car);
        a.renewAgentOrder();
        clock.increment();
        const auto now = clock.time();
        for (int step = 0; step < 2; ++step)
        {
            // A stop on the next tick must never duplicate a passage.
            if (step) clock.increment();
            auto* ev = dynamic_cast<VehicleEV*>(static_cast<Vehicle*>(&car));
            const double before = ev ? ev->batteryRemain() : 0;
#pragma omp parallel if(parallel) num_threads(2)
            {
#pragma omp single
                car.drive(step ? 0 : gain);
#pragma omp single
                map.finishQueuedMotions();
            }
            car.postact();
            for (int i = 0; i < 3; ++i)
            {
                lanes[i]->renewAgentOrder();
                const auto& agents = lanes[i]->agents();
                check.expect(i == final ? agents.size() == 1 && agents[0] == &car
                                        : agents.empty(), "only final lane owns the car");
                if (i) check.expect(lanes[i]->lastArrivalTime() == (i <= final ? now : 0),
                                    "same-tick arrival at each lane");
            }
            check.expect(car.location()->lane() == lanes[final], "final lane");
            check.near(car.distance(), offset, "local coordinate");
            check.near(car.location()->tripLength(), gain, "total displacement");
            check.expect(endA.records().size() == (final >= 1 ? 1u : 0u), "approach detector");
            check.expect(endB.records().size() == (final == 2 ? 1u : 0u), "short lane detector");
            check.expect(earlyC.records().size() == (final == 2 && offset >= 0.2 ? 1u : 0u),
                         "downstream detector");
            if (ev)
            {
                check.expect(ev->stepEnergy().hasRoadSample(), "road energy");
                check.near(before - ev->batteryRemain(), ev->stepEnergy().netRoadJ(),
                           "one battery update per tick");
            }
        }
    }

    int checkCrossings()
    {
        AppMates app(3600000);
        charging_test::initialize(app);
        app.getGVManager().resetFlag("VEHICLE_VELOCITY_HISTORY_RECORD", false);
        CSNodeFast junction("000010", "1111", nullptr);
        charging_test::configure(junction, 1, 60);
        charging_test::Checks check;
        auto run = [&](double left, double length, double gain, int final, double offset,
                       bool parallel = false)
        {
            crossing<TestCar>(check, junction, left, length, gain, final, offset, parallel);
            crossing<charging_test::EV>(check, junction, left, length, gain, final, offset, parallel);
        };
        run(0.5, 1, 0.25, 0, 9.75);
        run(0.5, 1, 0.5, 1, 0);
        run(0.5, 1, 1, 1, 0.5);
        run(0.5, 1, 1.5, 2, 0);
        run(0.5, 1, 2, 2, 0.5);
        run(0.25, 0.10, 0.62, 2, 0.27, true);
        return check.failures ? 1 : 0;
    }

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
    if (argc == 2 && std::string(argv[1]) == "--check-crossings")
    {
        return checkCrossings();
    }
    const std::string mode = argc > 1 ? argv[1] : "";
    if (mode == "--switch-link-detail" || mode == "--switch-link-summary")
    {
        MonitorSwitch app;
        app.initialize(argc - 1, argv + 1, 1);
        app.getReadySimulator();
        return app.run(mode == "--switch-link-detail");
    }
    AppCalc app;
    app.initialize(argc, argv, 1);
    app.getTimeManager().setUnit(50);
    app.getReadySimulator();
    return app.batchRun();
}

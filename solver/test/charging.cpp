#include "charging_fixture.hpp"
#include "../CSNodeFast.hpp"
#include "../CSNodeNormal.hpp"
#include "../VehicleGenerator.hpp"
#include "../VehicleEVTypeProperty.hpp"
#include "../VehicleEVEnergy.hpp"
#include "../VehicleTypeManager.hpp"
#include <array>
#include <limits>
#include <stdexcept>
#include <vector>

namespace
{
    using namespace charging_test;

    void evTypeGuard(Checks& check)
    {
        // Bypass file validation to exercise the construction-time checks.
        AppMates::getGVManager().resetFlag("FLAG_GEN_EV", true);
        auto& types = AppMates::getVehicleTypeManager();
        TypeGenerator generator;
        const VehicleType type(VehicleCategory::EV, 2);
        VehicleEV ev;
        check.expect(!generator._setVehicleBodyAttributes(&ev, type), "missing EV model");
        types.addProperty(new VehicleTypeProperty(
            type, 4.4, 1.8, 1.4, 1500, 1, 3, -5, 1, 0, 0));
        check.expect(!generator._setVehicleBodyAttributes(&ev, type), "non-EV property");
        const VehicleType valid(VehicleCategory::EV, 1);
        types.addProperty(new VehicleEVTypeProperty(
            valid, 4.4, 1.8, 1.4, 1500, 1, 3, -5, 1, 0, 0,
            50 * joulesPerKWh, 2.2, 0.3, 0.01, 0.9, 8));
        Vehicle car;
        check.expect(!generator._setVehicleBodyAttributes(&car, valid), "non-EV body");
        check.expect(generator._setVehicleBodyAttributes(&ev, valid)
                         && std::isfinite(ev.SOC()), "registered EV model");
    }

    void chargingWaypoints(Checks& check)
    {
        using Gates = std::vector<const Intersection*>;
        Intersection o("000001", "11", nullptr), d("000002", "11", nullptr);
        Intersection x("000010", "1111", nullptr), y("000011", "1111", nullptr);
        CSNodeFast a("000020", "1111", nullptr), b("000021", "1111", nullptr);
        CSNodeFast w("000022", "1111", nullptr);
        for (auto* node : {&o, &x, &y, &d})
        {
            node->setRDTable(nullptr);
        }
        w.setRDTable(nullptr);
        a.setRDTable(nullptr);
        b.setRDTable(nullptr);

        VehicleGlobalRoute plan;
        const Gates required {&o, &w, &d};
        plan.setGates(required);
        Route active;
        active.addIntersections({&o, &x, &y, &w, &d}, 123);
        // 経路の代入は古い経路を置き換える。Assignment replaces a nonempty path.
        Route copy;
        copy.addIntersection(&a, 45);
        copy = active;
        check.expect(copy == active && copy.cost() == 123, "replace path and cost");
        copy.clearIntersections();
        check.expect(active.intersections().size() == 5 && active.cost() == 123,
                     "independent paths after assignment");
        plan.setRoute(active);
        plan.setLastPassedIntersectionIndex(&o, &x);
        const auto first = plan.gatesForChargingStop(&x, &a);
        check.expect(first == Gates {&x, &a, &w, &d}, "insert A before W");
        check.expect(plan.gatesForChargingStop(&y, &b) == Gates {&y, &b, &w, &d},
                     "switch to B without A");
        check.expect(plan.gatesForChargingStop(&y, &d) == Gates {&y, &w, &d},
                     "direct choice retains W");
        check.expect(plan.gatesForChargingStop(&y, nullptr) == Gates {&y, &w, &d},
                     "cancel only the charging stop");
        check.expect(plan.gatesForChargingStop(&x, &a) == first, "reselect A once");
        check.expect(plan.gatesForChargingStop(&y, &w) == Gates {&y, &w, &d},
                     "mandatory station serves both purposes");
        check.expect(plan.gatesForChargingStop(&w, &a) == Gates {&w, &a, &d},
                     "anchor serves W once");
        check.expect(plan.gatesForChargingStop(&a, &a) == Gates {&a, &w, &d},
                     "anchor serves A once");
        check.expect(plan.gates() == required && plan.lastPassedGateIndex() == 0
                         && plan.start() == &o && plan.goal() == &d
                         && plan.lastPassedIntersectionIndex() == 1
                         && plan.route().intersections() == active.intersections()
                         && plan.route().cost() == 123,
                     "proposals leave OD, progress and active route untouched");

        plan.setLastPassedIntersectionIndex(&y, &w);
        check.expect(plan.gatesForChargingStop(&y, &b) == Gates {&y, &b, &d},
                     "do not reinsert visited W");
        plan.setGates({&o, &w, &a, &w, &d});
        plan.setLastPassedGateIndex(&a);
        check.expect(plan.gatesForChargingStop(&y, &a) == Gates {&y, &w, &a, &w, &d},
                     "early pass of A cannot consume W or reorder required visits");
        plan.setLastPassedGateIndex(&w);
        check.expect(plan.gatesForChargingStop(&y, nullptr) == Gates {&y, &a, &w, &d},
                     "cancellation preserves mandatory A and repeated W");
    }

    void repeatedVisits(Checks& check)
    {
        auto& clock = AppMates::getTimeManager();
        const auto old = clock.time();
        CSNodeNormal station("000003", "11", nullptr);
        configure(station, 1, 5);
        EV car, ahead;
        car.prepare(station, 50, 39.5);
        const auto& visits = car.chargingVisits();
        check.expect(visits.empty(), "no visit before admission");
        clock.setTime(0);
        station.addEV(&car);
        station.addEV(&car);
        for (int step = 1; step <= 3600; ++step)
        {
            clock.setTime(step * 100);
            car.chargeStepJ();
        }
        using Stage = ChargingVisit::Stage;
        check.expect(visits.size() == 1 && visits.front().stage == Stage::Charged
                     && visits.front().finish == 360000
                     && visits.front().durations(360100).service == 360000
                     && visits.front().durations(360100).dwell == 360100,
                     "5 kW, 50 kWh, 79 to 80 percent then removal");
        if (!visits.empty())
        {
            check.near(visits.front().entrySOC, 0.79, "normal arrival SOC");
            check.near(visits.front().finishSOC, 0.80, "normal delivery end SOC");
        }
        // Reuse the same station ID. A second admission must not reuse any clocks.
        car.setRestartTime(360100);
        clock.setTime(400000);
        ahead.prepare(station, 50, 35);
        station.addEV(&ahead);
        car.prepare(station, 50, 39);
        station.addEV(&car);
        check.expect(visits.size() == 2 && visits[0].station == visits[1].station
                     && visits[1].stage == Stage::Waiting
                     && visits[1].durations(400300).wait == 300
                     && visits[1].durations(400300).service == 0,
                     "revisit censored during second wait");
        clock.setTime(400500);
        station.removeEV(&ahead);
        check.expect(visits.size() == 2 && visits[1].stage == Stage::Charging
                     && visits[1].durations(400600).wait == 500
                     && visits[1].durations(400600).service == 100
                     && visits[0].durations(400600).dwell == 360100,
                     "first visit preserved while second charges");
        if (visits.size() == 2)
        {
            check.near(visits[0].entrySOC, 0.79, "first entry stays immutable");
            check.near(visits[0].finishSOC, 0.80, "first completion stays immutable");
            check.near(visits[1].entrySOC, 0.78, "second arrival at the same station");
        }
        clock.setTime(old);
    }

    void perVehiclePower(Checks& check)
    {
        for (int places : {1, 100, 200})
        {
            CSNodeNormal station("000003", "11", nullptr);
            configure(station, places, 5);
            EV car;
            car.prepare(station, 50, 30);
            station.addEV(&car);
            check.near(station.outPower(), 5, "per-EV rating (kW)");
            check.near(car.chargeStepJ(), 500, "one EV in 100 ms (J)");
        }
    }

    void individualCommands(Checks& check)
    {
        for (bool reverse : {false, true})
        {
            CSNodeNormal station("000031", "11", nullptr);
            configure(station, 3, 5);
            station.setOutPower(3);
            EV a, b, c, d;
            a.setId("A");
            b.setId("B");
            c.setId("C");
            d.setId("D");
            for (auto* car : {reverse ? &c : &a, &b, reverse ? &a : &c, &d})
            {
                car->prepare(station, 50, 30);
                station.addEV(car);
            }
            check.expect(station.setOutPower("A", 2) && station.setOutPower("B", 3)
                             && station.setOutPower("C", 5), "three connected IDs");
            check.expect(!station.setOutPower("", 2) && !station.setOutPower("D", 1)
                             && !station.clearOutPower("unknown") && !station.setOutPower("A", -1)
                             && !station.setOutPower("A", std::numeric_limits<double>::infinity())
                             && !station.setOutPower("A", std::numeric_limits<double>::quiet_NaN()),
                         "invalid or queued commands leave allocations intact");
            check.near(station.chargingTimeForRouting(&a), 18000, "10 kWh at individual 2 kW");
            station.initCharge();
            check.near(c.chargeStepJ(), 500, "C 5 kW");
            check.near(a.chargeStepJ(), 200, "A 2 kW");
            check.near(b.chargeStepJ(), 300, "B 3 kW");
            check.near(station.instantaneousCharge(), 1000, "10 kW delivered for 100 ms");
            check.expect(station.setOutPower("A", 0) && station.clearOutPower("B")
                             && station.setOutPower("C", 8), "pause, reset, cap");
            check.expect(std::isinf(station.chargingTimeForRouting(&a)), "paused prediction");
            station.initCharge();
            check.near(a.chargeStepJ(), 0, "paused A");
            check.near(b.chargeStepJ(), 300, "B uses common command");
            check.near(station.instantaneousCharge(), 300, "sum only applied energy");
            check.near(c.chargeStepJ(), 500, "individual limit follows the rating");
            station.removeEV(&a);
            check.expect(!station.setOutPower("A", 1), "disconnect expires commands");
            check.near(d.chargeStepJ(), 300, "promoted waiter cannot inherit pause");
            station.removeEV(&d);
            station.addEV(&a);
            check.near(a.chargeStepJ(), 300, "reconnect same pointer and ID");
            station.setOutPower("A", 1);
            station.setChargingConversion(CSNodeBase::PowerBasis::AC, .8);
            station.setSitePowerKW(5);
            station.initCharge();
            check.near(c.chargeStepJ(), 160, "AC allocation C");
            check.near(b.chargeStepJ(), 160, "AC allocation B");
            check.near(a.chargeStepJ(), 80, "AC command A");
            check.near(station.instantaneousCharge(), 400, "site AC power converted once");
        }

        CSNodeNormal ambiguous("000033", "11", nullptr);
        configure(ambiguous, 2, 5);
        EV first, second;
        for (auto* ev : {&first, &second})
        {
            ev->setId("duplicate");
            ev->prepare(ambiguous, 50, 30);
            ambiguous.addEV(ev);
        }
        check.expect(!ambiguous.setOutPower("duplicate", 0)
                         && !ambiguous.clearOutPower("duplicate"), "ambiguous IDs rejected");
        check.near(first.chargeStepJ() + second.chargeStepJ(), 1000, "neither connection changed");
    }

    void commands(Checks& check)
    {
        CSNodeNormal station("000003", "11", nullptr);
        configure(station, 200, 5);
        EV car;
        car.prepare(station, 50, 30);
        station.addEV(&car);
        station.setRatingPower(4);
        check.near(station.outPower(), 4, "no command follows rating");
        station.setRatingPower(5);
        station.setOutPower(8);
        check.near(station.outPower(), 5, "command capped at rating");
        station.setOutPower(3);
        station.setRatingPower(4);
        check.near(station.outPower(), 3, "derating preserves command");
        check.near(station.chargingTimeForRouting(&car), 12000, "10 kWh at 3 kW");
        check.near(car.chargeStepJ(), 300, "controlled delivery (J)");
        station.setRatingPower(2);
        check.near(station.outPower(), 2, "rating below command");
        station.setRatingPower(5);
        check.near(station.outPower(), 3, "command survives temporary cap");
        station.setOutPower(0);
        station.setRatingPower(6);
        check.expect(!station.availableForCharging() && car.isChargingInCS(),
                     "zero limit blocks selection but retains the connection");
        check.near(car.chargeStepJ(), 0, "explicit stop survives rating change");
        station.setOutPower(5);
        check.expect(station.availableForCharging(), "normal station available after restart");
        check.near(car.chargeStepJ(), 500, "resume delivery (J)");
    }

    void occupancy(Checks& check)
    {
        CSNodeNormal station("000003", "11", nullptr);
        configure(station, 200, 5);
        std::array<EV, 10> cars;
        for (auto& car : cars)
        {
            car.prepare(station, 50, 30);
        }
        station.setOutPower(5);
        check.near(station.chargingTimeForRouting(&cars.back()), 7200, "empty station");
        for (int i = 0; i < 9; ++i)
        {
            station.addEV(&cars[i]);
        }
        check.near(station.chargingTimeForRouting(&cars.back()), 7200, "nine busy ports");
        station.addEV(&cars.back());
        for (auto& car : cars)
        {
            check.expect(car.isChargingInCS(), "missing charging vehicle");
            check.near(car.chargeStepJ(), 500, "simultaneous per-EV delivery (J)");
        }
    }

    void targetAndStop(Checks& check, CSNodeBase& station)
    {
        configure(station, 4, 6);
        EV car;
        for (double energy : {-1.0, 7.9, 8.0, 9.0, 11.0})
        {
            car.prepare(station, 10, energy);
            const double before = car.batteryRemain();
            station.setOutPower(6);
            const double expected = energy < 0 ? 4800 : (energy < 8 ? 60 : 0);
            check.near(station.chargingTimeForRouting(&car), expected, "time to 80% (s)");
            station.setOutPower(0);
            const double seconds = station.chargingTimeForRouting(&car);
            if (energy < 8)
            {
                check.expect(std::isinf(seconds) && seconds > 0, "unavailable station");
            }
            else
            {
                check.near(seconds, 0, "already at target with no power");
            }
            check.near(car.batteryRemain(), before, "estimate changed battery");
        }
    }

    void fastService(Checks& check)
    {
        const auto originalUnit = AppMates::getTimeManager().unit();
        for (bool reverse : {false, true})
        {
            FastPorts ports;
            auto& station = ports.station;
            EV shortJob, longJob;
            shortJob.prepare(station, 50, 39);
            longJob.prepare(station, 50, 31);

            auto checkService = [&]() {
                const auto line = station.waitingVehicles();
                const auto assigned = station.chargingVehicles();
                const double wait = station.estimatedWaitingTime();
                for (int ms : {100, 200, 1000})
                {
                    AppMates::getTimeManager().setUnit(ms);
                    check.near(station.chargingTimeForRouting(&shortJob), 60, "1 kWh (s)");
                    check.near(station.chargingTimeForRouting(&longJob), 540, "9 kWh (s)");
                }
                check.expect(station.waitingVehicles() == line, "changed queue");
                check.expect(station.chargingVehicles() == assigned, "changed assignments");
                check.near(station.estimatedWaitingTime(), wait, "changed wait");
            };
            checkService();
            ports.fill(reverse);
            station.renewEstimatedWaitingTime();
            checkService();
            ports.enqueue();
            check.expect(ports.waiter.isWaiting() && !ports.waiter.isChargingInCS(),
                         "missing waiter");
            checkService();
            const auto gain = ports.waiter.addBatteryRemain(12 * joulesPerKWh);
            check.near(gain.rejectedJ, joulesPerKWh, "waiter overflow");
            check.near(ports.waiter.batteryRemain(), 50 * joulesPerKWh, "immediate cap");
            checkService();
            check.near(ports.waiter.batteryRemain(), 50 * joulesPerKWh, "changed waiter");
            station.setOutPower(30);
            check.near(station.chargingTimeForRouting(&shortJob), 120, "30 kW limit (s)");
            check.near(shortJob.batteryRemain(), 39 * joulesPerKWh, "changed requester");
        }
        AppMates::getTimeManager().setUnit(originalUnit);
    }

    void singleFastPort(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        EV requester, other;
        requester.prepare(station, 10, 2);
        other.prepare(station, 10, 7);
        check.near(station.chargingTimeForRouting(&requester), 360, "idle fast port");
        station.addEV(&other);
        check.near(station.chargingTimeForRouting(&requester), 360, "busy fast port");
        requester.prepare(station, 10, 9);
        check.near(station.chargingTimeForRouting(&requester), 0, "no charge needed");
    }

    void explicitTargets(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        EV car;
        car.prepare(station, 50, 10);
        auto seconds = [&](double targetKWh) {
            return CSNodeBase::chargingDurationSeconds(
                50 * joulesPerKWh, car.batteryRemain(), targetKWh * joulesPerKWh,
                station.outPower());
        };
        check.near(seconds(15), 300, "10 to 15 kWh (s)");
        check.near(seconds(40), 1800, "10 to 40 kWh (s)");
        check.near(seconds(15), 300, "repeated trial (s)");
        check.expect(std::isinf(seconds(51)), "target above capacity");
        check.near(station.chargingTimeForRouting(&car), 1800, "default target (s)");
        check.near(station.estimatedWaitingTime(), 0, "wait on idle port (s)");
        check.near(car.batteryRemain(), 10 * joulesPerKWh, "trial changed battery");
    }

    void checkWait(Checks& check, CSNodeFast& station, double expected, const char* label)
    {
        const auto line = station.waitingVehicles();
        const auto assigned = station.chargingVehicles();
        std::vector<double> energies;
        for (auto* ev : line)
        {
            energies.push_back(ev->batteryRemain());
        }
        station.renewEstimatedWaitingTime();
        check.near(station.estimatedWaitingTime(), expected, label);
        check.expect(station.waitingVehicles() == line, "prediction changed FIFO order");
        check.expect(station.chargingVehicles() == assigned, "prediction reassigned a port");
        for (std::size_t i = 0; i < line.size(); ++i)
        {
            check.near(line[i]->batteryRemain(), energies[i], "prediction changed battery");
        }
    }

    void fastWaiting(Checks& check)
    {
        const auto originalUnit = AppMates::getTimeManager().unit();
        for (int ms : {100, 200, 1000})
        {
            AppMates::getTimeManager().setUnit(ms);
            CSNodeFast single("000019", "1111", nullptr);
            configure(single, 1, 60);
            EV car;
            car.prepare(single, 50, 39);
            single.addEV(&car);
            checkWait(check, single, 60, "one port (s)");
            for (bool reverse : {false, true})
            {
                FastPorts ports;
                auto& station = ports.station;
                ports.fill(reverse);
                checkWait(check, station, 60, reverse ? "1,9 (s)" : "9,1 (s)");
                ports.enqueue();
                checkWait(check, station, 120, "one queued (s)");
                station.setOutPower(30);
                checkWait(check, station, 240, "half power (s)");
                station.setOutPower(60);
                // The 8 kWh job occupies the faster port until 600 s.
                // The following 2 kWh job must switch to the port free at 540 s.
                EV large, small;
                ports.enqueue(large, 8);
                checkWait(check, station, 540, "earliest port changed (s)");
                ports.enqueue(small, 2);
                checkWait(check, station, 600, "FIFO across ports (s)");
            }
        }
        AppMates::getTimeManager().setUnit(originalUnit);
    }

    void waitAvailability(Checks& check)
    {
        auto unavailable = [&](CSNodeFast& station) {
            check.expect(!station.availableForCharging(), "fast station unavailable");
            station.renewEstimatedWaitingTime();
            const double wait = station.estimatedWaitingTime();
            check.expect(std::isinf(wait) && wait > 0, "unavailable wait");
        };
        CSNodeFast closed("000019", "1111", nullptr);
        configure(closed, 0, 60);
        unavailable(closed);

        FastPorts ports;
        auto& station = ports.station;
        checkWait(check, station, 0, "empty");
        station.setOutPower(0);
        unavailable(station);
        station.setOutPower(60);
        ports.enqueue(ports.first, 9);
        checkWait(check, station, 0, "one free port");
        ports.enqueue(ports.second, 1);
        station.setOutPower(0);
        unavailable(station);
        station.setOutPower(60);
        check.expect(station.availableForCharging(), "fast station available after restart");
        checkWait(check, station, 60, "resumed");
        ports.second.addBatteryRemain(12 * joulesPerKWh);
        checkWait(check, station, 0, "over target");
        ports.enqueue();
        checkWait(check, station, 60, "waiter takes completed port");
    }

    void publishedWait(Checks& check)
    {
        FastPorts ports;
        auto& station = ports.station;
        ports.fill();
        checkWait(check, station, 60, "before actions");

        // During parallel actions, routing reads only the preceding refresh.
        double observed = -1;
#pragma omp parallel sections num_threads(2)
        {
#pragma omp section
            {
                ports.second.addBatteryRemain(0.5 * joulesPerKWh);
                ports.enqueue();
            }
#pragma omp section
            {
                observed = station.estimatedWaitingTime();
            }
        }
        check.near(observed, 60, "parallel reader");
        check.near(station.estimatedWaitingTime(), 60, "unchanged until refresh");
        checkWait(check, station, 90, "updated energy and queue");
        ports.second.setChargingInCS(false);
        station.removeEV(&ports.second);
        check.expect(ports.waiter.isChargingInCS(), "waiter not promoted");
        checkWait(check, station, 60, "after promotion");
    }

    void delayedInformation(Checks& check)
    {
        using Status = CSWaitInformation::Status;
        using Strategy = EV::CostStrategy;
        auto& gv = AppMates::getGVManager();
        auto& clock = AppMates::getTimeManager();
        const auto original = clock.time();
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", true);
        gv.resetNumeric("CS_WAIT_OBSERVATION_INTERVAL_MS", 60000);
        gv.resetNumeric("CS_WAIT_DELIVERY_DELAY_MS", 30000);
        gv.resetNumeric("CS_WAIT_MAX_AGE_MS", 89000);
        gv.resetNumeric("CS_WAIT_FALLBACK_SECONDS", 5);
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        struct Tester : EV
        {
            void receive(bool value) { _canReceiveWaitingInfo = value; }
        };
        Tester receiver, ordinary;
        receiver.receive(true);
        ordinary.receive(false);
        for (EV* ev : {&receiver, &ordinary})
        {
            ev->prepare(station, 50, 39);
            ev->setRoutingParams({0, 1, 0, 0, 0, 1, 0, 2});
        }
        auto verify = [&](ulint time, Status status, double seconds) {
            clock.setTime(time);
            const auto report = station.waitingInformation(true, time);
            check.expect(report.status == status, "delivery state");
            const auto cost = receiver.cost(20, station, Strategy::WAITING_SUM_COST);
            check.near(cost.waiting, seconds, "received or fallback wait [s]");
            check.near(cost.total(), 20 + 60 + 2 * seconds, "weighted waiting cost");
            const auto other = station.waitingInformation(false, time);
            check.expect(other.status == Status::Uninformed && other.deliveryMs == 0
                         && other.observationMs == 0, "no report for uninformed EV");
            check.near(ordinary.cost(20, station, Strategy::WAITING_SUM_COST).total(), 90,
                       "uninformed EV uses fallback");
            check.near(receiver.cost(20, station, Strategy::SUM_COST).total(), 80,
                       "SUM_COST excludes wait");
        };
        verify(0, Status::NoObservation, 5);
        EV occupant;
        occupant.prepare(station, 50, 40 - 10.0 / 60);
        station.addEV(&occupant);
        station.renewEstimatedWaitingTime();
        verify(29999, Status::Pending, 5);
        verify(30000, Status::Delivered, 10);
        occupant.addBatteryRemain(-110 * 60000.0);
        clock.setTime(59000);
        station.renewEstimatedWaitingTime();
        check.near(station.estimatedWaitingTime(), 120, "physical queue refreshed between samples");
        clock.setTime(60000);
        station.renewEstimatedWaitingTime();
        verify(89000, Status::Delivered, 10);
        verify(89001, Status::Expired, 5);
        verify(90000, Status::Delivered, 120);
        const auto delivered = station.waitingInformation(true, 90000);
        check.expect(delivered.observationMs == 60000 && delivered.deliveryMs == 90000,
                     "observation and delivery timestamps");
        // A valid old report cannot reopen a physically disabled station.
        clock.setTime(120000);
        station.setOutPower(0);
        station.renewEstimatedWaitingTime();
        check.near(receiver.cost(20, station, Strategy::WAITING_SUM_COST).total(), EV::MAX_COST,
                   "live admission restriction wins");
        station.setOutPower(60);
        verify(150000, Status::Unavailable, 5);
        clock.setTime(0);
        station.renewEstimatedWaitingTime();
        verify(0, Status::Pending, 5);
        station.removeEV(&occupant);
        clock.setTime(original);
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", false);
        gv.resetNumeric("CS_WAIT_OBSERVATION_INTERVAL_MS", 0);
        gv.resetNumeric("CS_WAIT_DELIVERY_DELAY_MS", 0);
        gv.resetNumeric("CS_WAIT_MAX_AGE_MS", 0);
        gv.resetNumeric("CS_WAIT_FALLBACK_SECONDS", 0);
    }

    void routingProfiles(Checks& check)
    {
        std::vector<std::string> row {"0", "1", "0", "0", "0", "0.5", "0"};
        VehicleGenerator generator(nullptr);
        generator.addRoutingParam(VehicleGenerator::parseRoutingParam(row));
        row.push_back("0");
        generator.addRoutingParam(VehicleGenerator::parseRoutingParam(row));
        const auto& profiles = generator.routingParams();
        check.near(profiles.at(0).at(7), 1, "legacy wait weight");
        check.near(profiles.at(1).at(7), 0, "explicit zero wait weight");
        for (const auto* value : {"", "-1", "nan", "inf", "2x", "1e999"})
        {
            row.back() = value;
            check.expect(VehicleGenerator::parseRoutingParam(row).empty(), "invalid wait weight");
        }
        row.back() = "1";
        row.push_back("1");
        check.expect(VehicleGenerator::parseRoutingParam(row).empty(), "too many weights");
        row.resize(6);
        check.expect(VehicleGenerator::parseRoutingParam(row).empty(), "too few weights");

        EV car;
        for (double weight : {-1.0, std::numeric_limits<double>::infinity(),
                              std::numeric_limits<double>::quiet_NaN()})
        {
            bool rejected = false;
            try
            {
                car.setRoutingParams({0, 1, 0, 0, 0, 0, 0, weight});
            }
            catch (const std::invalid_argument&)
            {
                rejected = true;
            }
            check.expect(rejected, "invalid wait weight in direct assignment");
        }
    }

    void stationCosts(Checks& check)
    {
        using Strategy = EV::CostStrategy;
        const EV::CSCost legacy = {123, 2, 3, 4};
        check.near(legacy.total(), 132, "legacy callback");
        const auto originalUnit = AppMates::getTimeManager().unit();
        FastPorts ports;
        ports.fill();
        auto& station = ports.station;
        station.charger(0)->prices()[0] = 100;
        station.charger(1)->prices()[0] = 300;
        Intersection goal("000002", "11", nullptr);
        goal.setRDTable(nullptr);
        EV car;
        for (int ms : {100, 200, 1000})
        {
            AppMates::getTimeManager().setUnit(ms);
            station.renewEstimatedWaitingTime();
            car.prepare(station, 50, 39);
            // A distinct road time weight catches a second conversion of seconds.
            car.setRoutingParams({0, 7, 0, 0, 0, 1, 0});
            const auto waiting = car.cost(123, station, Strategy::WAITING_SUM_COST);
            check.near(waiting.waiting, 60, "raw wait (s)");
            check.near(waiting.chargeSeconds, 60, "raw service (s)");
            check.near(waiting.total(), 123 + 120, "one wait and one charge");
            for (auto mode : {Strategy::COST, Strategy::SUM_COST})
            {
                const auto service = car.cost(123, station, mode);
                check.near(service.waitCost, 0, "wait excluded");
                check.near(service.total(), 123 + 60, "service only");
            }

            car.setRoutingParams({0, 7, 0, 0, 0, 0.5, 0, 2});
            const auto split = car.cost(123, station, Strategy::WAITING_SUM_COST);
            check.near(split.chargeTime, 30, "independent service weight");
            check.near(split.waitCost, 120, "independent wait weight");
            check.near(split.total(), 123 + 150, "independent time costs");
            car.setRoutingParams({0, 7, 0, 0, 0, 0, 0});
            const auto reset = car.cost(123, station, Strategy::WAITING_SUM_COST);
            check.near(reset.total(), 123 + 60, "legacy wait after override");

            // 5 kWh at 60 kW, 20 JPY/min. Neither a service stop nor a
            // direct trip to an ordinary destination is a station passage.
            car.prepare(station, 50, 35);
            car.setRoutingParams({0, 7, 0, 0, 0, 20.0 / 60, 2, 20.0 / 60});
            const double road = 123;
            const auto sum = car.cost(road, station, Strategy::SUM_COST);
            const auto via = car.cost(road, station, Strategy::WAITING_SUM_COST);
            const auto direct = car.cost(633, goal, Strategy::WAITING_SUM_COST);
            check.near(via.chargeSeconds, 300, "5 kWh service (s)");
            check.near(via.waiting, 60, "unchanged wait (s)");
            check.near(via.chargeTime, 100, "service cost");
            check.near(via.waitCost, 20, "waiting cost");
            check.near(via.yen, 400, "one weighted mean price");
            check.near(sum.total(), road + 500, "sum without waiting");
            check.near(via.total(), road + 520, "sum with waiting");
            check.near(direct.total(), 633, "direct road cost only");
            check.near(direct.waiting + direct.chargeSeconds, 0, "direct time");
            check.near(direct.waitCost + direct.chargeTime + direct.yen, 0, "direct CS cost");
            check.expect(sum.total() < direct.total() && direct.total() < via.total(),
                         "candidate ordering");
            car.setRoutingParams({0, 7, 0, 0, 0, 20.0 / 60, 2, 0});
            const auto freeWait = car.cost(road, station, Strategy::WAITING_SUM_COST);
            check.near(freeWait.waiting, 60, "zero wait weight preserves raw wait");
            check.near(freeWait.total(), sum.total(), "zero wait weight removes only wait");
            check.expect(freeWait.total() < direct.total(), "wait weight reverses ranking");
        }
        AppMates::getTimeManager().setUnit(originalUnit);
    }

    void stationFinalists(Checks& check)
    {
        using namespace charging_choice;
        using Strategy = EV::CostStrategy;
        using Trial = EV::ChargingRouteTrial;
        using Delta = EV::CSCost::Delta;
        CSNodeFast a("000019", "1111", nullptr), b("000020", "1111", nullptr);
        CSNodeNormal destination("000004", "11", nullptr);
        configure(a, 1, 60);
        configure(b, 1, 60);
        configure(destination, 1, 3);
        EV occupant, car;
        occupant.prepare(a, 50, 35);
        a.addEV(&occupant);
        a.renewEstimatedWaitingTime();
        b.renewEstimatedWaitingTime();
        car.prepare(a, 50, 39);
        car.setRoutingParams({0, 1, 0, 0, 0, 1, 0, 1});
        const auto first = car.cost(60 + 40, a, Strategy::WAITING_SUM_COST);
        const auto second = car.cost(120 + 40, b, Strategy::WAITING_SUM_COST);
        check.near(first.waiting, 300, "A queue [s]");
        check.near(first.total() - second.total(), 240, "B gains 240 s after waiting");
        a.removeEV(&occupant);

        const Options quantities {{Kind::Fast, "A", 40, 0}, {Kind::Fast, "A", 10, 1},
            {Kind::Fast, "A", 20, 2}, {Kind::Fast, "B", 30, 3},
            {Kind::External, "outside", 50, 4}, {Kind::Fast, "C", 45, 5},
            {Kind::Fast, "D", maxCost, 6},
            {Kind::Fast, "E", std::numeric_limits<double>::quiet_NaN(), 7}};
        const auto two = finalists(quantities, 2);
        check.expect(two.size() == 3 && two[0].index == 1 && two[1].index == 3
                     && two[2].index == 4, "two distinct local stations plus external");
        const auto tied = finalists({{Kind::Fast, "A", 1, 0}, {Kind::Fast, "B", 2, 1},
            {Kind::Fast, "C", 2, 2}, {Kind::Destination, "D", 0, 3},
            {Kind::Direct, "D", 0, 4}}, 2);
        check.expect(tied.size() == 5 && tied[1].index == 1 && tied[2].index == 2,
                     "retain all cutoff ties and separate terminal actions");

        EV::ChargingCandidates plans;
        auto add = [&](const Intersection* target, double route, double passage) {
            Trial plan;
            plan.status = Trial::Status::Valid;
            plan.route.addIntersection(target, route);
            plan.passCostToGoal = passage;
            plans.add(target, &destination, std::move(plan), EV::CSCost(route));
        };
        add(&a, 728.498, 0);
        add(&b, 728.498, 400);
        plans.compareRoadCosts(&destination);
        check.expect(plans.costs.front().delta == Delta::NotTried, "direct skipped");
        add(&destination, 339.750, 0);
        plans.compareRoadCosts(&destination);
        check.expect(plans.options.back().kind == Kind::Destination, "destination outside k");
        check.near(plans.costs[0].deltaRoad, 388.748, "remaining trip detour");
        check.near(plans.costs[1].deltaRoad, -11.252, "signed difference without passage");
        plans.plans.back().status = Trial::Status::NoRoute;
        plans.compareRoadCosts(&destination);
        check.expect(plans.costs.front().delta == Delta::NoDirect, "no valid direct trip");
    }

    void zeroWeightAndUnavailable(Checks& check)
    {
        using Strategy = EV::CostStrategy;
        FastPorts ports;
        ports.fill();
        auto& station = ports.station;
        station.renewEstimatedWaitingTime();
        EV car;
        car.prepare(station, 50, 39);
        car.setRoutingParams({0, 1, 0, 0, 0, 0, 0, 0});
        const auto zero = car.cost(123, station, Strategy::WAITING_SUM_COST);
        check.near(zero.total(), 123, "zero station weights");
        check.near(zero.chargeSeconds, 60, "zero weight preserves service");
        check.near(zero.waiting, 60, "zero weight preserves wait");

        station.setOutPower(0);
        station.renewEstimatedWaitingTime();
        check.near(car.cost(123, station, Strategy::SUM_COST).total(), EV::MAX_COST,
                   "unavailable service at zero weight");
        car.prepare(station, 50, 40);
        check.near(station.chargingTimeForRouting(&car), 0, "target already reached");
        check.near(car.cost(123, station, Strategy::COST).total(), EV::MAX_COST,
                   "disabled port at target");
        car.prepare(station, 50, 39);
        station.setOutPower(60);
        // Service is back, but the last published wait is still unavailable.
        check.near(car.cost(123, station, Strategy::WAITING_SUM_COST).total(),
                   EV::MAX_COST, "unavailable wait at zero weight");
        check.near(car.cost(123, station, Strategy::SUM_COST).total(), 123,
                   "unused wait must not affect SUM_COST");
        station.renewEstimatedWaitingTime();
        station.charger(0)->prices()[0] = std::numeric_limits<double>::quiet_NaN();
        check.near(car.cost(123, station, Strategy::COST).total(), EV::MAX_COST,
                   "non-finite price");
    }

    void fastQuantities(Checks& check)
    {
        using namespace charging_quantity;
        Policy p {40, 20, .8, .56, 0, 0, 0};
        Demand leg;
        leg.consume(12 * kWh);
        const auto valid = [](const Plan&) { return true; };
        auto plans = [&](double power) {
            return proposals(p, 50 * kWh, 10 * kWh, 3 * kWh, power, 1, leg);
        };
        const auto small = choose(plans(60), 0, valid);
        check.near(small.requestJ / kWh, 5, "minimum battery gain [kWh]");
        check.near(small.laterJ / kWh, 25, "later energy [kWh]");
        check.near(small.serviceSeconds, 300, "five minutes");
        check.near(small.paymentYen, 200, "current payment");
        check.near(small.totalYen(0), 700, "cheaper later");
        p.laterPricePerKWh = 40;
        check.near(choose(plans(60), 0, valid).requestJ / kWh, 5, "buy less on ties");
        p.laterPricePerKWh = 80;
        const auto large = choose(plans(60), 0, valid);
        check.near(large.requestJ / kWh, 30, "target gain [kWh]");
        check.near(large.serviceSeconds, 1800, "thirty minutes");
        check.near(large.totalYen(0), 1200, "cheaper now");
        check.near(choose(plans(60), 0, [](const Plan& p) { return p.requestJ < 10 * kWh; })
                       .requestJ / kWh, 5, "reject cheap infeasible larger purchase");
        check.expect(plans(60).size() == 2, "merge duplicate target and terminal quantities");
        p.pricePerKWh = 41;
        check.near(plans(60).front().paymentYen - small.paymentYen, 5, "small tariff slope");
        check.near(plans(60).back().paymentYen - large.paymentYen, 30, "large tariff slope");
        p.pricePerKWh = 40;
        p.budgetYen = 199;
        check.expect(plans(60).empty(), "budget below minimum");
        p.budgetYen = 0;
        p.maxSeconds = 240;
        check.expect(plans(60).empty() && plans(0).empty(), "known four-minute cap and zero power");
        const auto limited = choose(plans(75), 0, valid);
        check.near(limited.requestJ / kWh, 5, "75 kW fits four minutes");
        check.expect(proposals(p, 50 * kWh, 50 * kWh, 3 * kWh, 60, 1, leg).empty(),
                     "full battery has no charging option");
        leg.consume(-8 * kWh);
        check.expect(plans(60).empty(), "later recovery cannot pay for an earlier ascent");

        struct Customer : EV
        {
            void request(CSNodeBase& station, const Plan& plan, double arrivalKWh)
            {
                prepare(station, 50, arrivalKWh);
                setTargetCS(&station);
                _quantity = plan;
                station.addEV(this);
            }
        };
        const auto unit = AppMates::getTimeManager().unit();
        AppMates::getTimeManager().setUnit(300000);
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 75);
        Customer fullDelivery;
        fullDelivery.request(station, limited, 10);
        check.expect(station.applyChargingStep(&fullDelivery), "complete planned delivery");
        ev_energy::RouteBudget covered {fullDelivery.batteryRemain(), 50 * kWh, 3 * kWh};
        check.expect(covered.consume(12 * kWh), "five kWh reaches the exact reserve");
        check.near(covered.remainingJ / kWh, 3, "reserve after full delivery");
        station.removeEV(&fullDelivery);
        Customer car;
        car.request(station, limited, 10);
        station.setOutPower(60);
        check.near(station.chargingTimeForRouting(&car), 240, "revised port release");
        check.expect(station.applyChargingStep(&car), "time limit releases port");
        const auto& curtailed = car.chargingVisits().back().quantity;
        check.near(curtailed.acceptedJ / kWh, 4, "accepted within four minutes");
        check.near(curtailed.shortfallJ() / kWh, 1, "actual delivery shortfall");
        check.expect(std::string(curtailed.reason) == "time_limit", "curtailment reason");
        ev_energy::RouteBudget onward {car.batteryRemain(), 50 * kWh, 3 * kWh};
        check.expect(!onward.consume(12 * kWh), "actual energy cannot cover the leg");
        station.removeEV(&car);

        station.setChargingConversion(CSNodeBase::PowerBasis::Battery, .8);
        Customer revised;
        revised.request(station, small, 11.125);
        const double before = station.instantaneousCharge();
        check.expect(station.applyChargingStep(&revised), "fractional last step");
        const auto& actual = revised.chargingVisits().back().quantity;
        check.near(actual.confirmedJ / kWh, 3.875, "confirmed request at real arrival");
        check.near(revised.batteryRemain() / kWh, 15, "stop at planned absolute energy");
        check.near(actual.billedKWh, 3.875 / .8, "metered AC energy");
        check.near(actual.paymentYen(), 40 * 3.875 / .8, "payment on accepted AC energy");
        check.near(station.instantaneousCharge() - before, actual.acceptedJ, "station balance");
        station.removeEV(&revised);
        Customer met;
        met.request(station, small, 15);
        check.expect(met.chargingVisits().empty() && !met.isWaiting(), "skip zero admission");
        Customer offline;
        offline.request(station, small, 10);
        station.setOutPower(0);
        check.expect(station.applyChargingStep(&offline)
                     && offline.chargingVisits().back().quantity.acceptedJ == 0,
                     "release after loss of power");
        station.removeEV(&offline);

        CSNodeNormal normal("000032", "11", nullptr);
        configure(normal, 1, 5);
        Customer paused;
        paused.setId("P");
        paused.request(normal, small, 10);
        check.expect(normal.setOutPower("P", 0) && !normal.applyChargingStep(&paused)
                         && paused.isChargingInCS(), "zero command keeps the quantity session");
        check.expect(normal.clearOutPower("P") && !normal.applyChargingStep(&paused)
                         && normal.instantaneousCharge() > 0, "resume the same quantity session");
        normal.removeEV(&paused);

        CSNodeNormal site("000034", "11", nullptr);
        configure(site, 2, 75);
        site.setSitePowerKW(75);
        Customer timed;
        timed.setId("T");
        timed.request(site, limited, 10);
        EV other;
        other.setId("U");
        other.prepare(site, 50, 10);
        site.addEV(&other);
        check.expect(site.setOutPower("T", 0), "pause one timed session");
        site.initCharge();
        check.expect(!site.applyChargingStep(&timed), "keep paused connection under site limit");
        check.near(timed.chargingVisits().back().quantity.seconds, 0, "do not spend timed allowance");
        check.near(other.chargeStepJ(), 75 * 300000, "active connection receives full site power");
        site.removeEV(&other);
        check.expect(site.clearOutPower("T"), "restore timed connection");
        site.initCharge();
        check.expect(site.applyChargingStep(&timed), "resume and finish in 240 s");
        check.near(timed.chargingVisits().back().quantity.seconds, 240, "active charging time");
        check.near(site.instantaneousCharge(), 5 * kWh, "only requested energy accepted");
        site.removeEV(&timed);
        AppMates::getTimeManager().setUnit(unit);
    }

    void fastPortControl(Checks& check)
    {
        FastPorts ports;
        ports.fill();
        check.expect(ports.first.isChargingInCS() && ports.second.isChargingInCS(),
                     "both fast ports assigned");
        const auto originalUnit = AppMates::getTimeManager().unit();
        for (int ms : {100, 200})
        {
            AppMates::getTimeManager().setUnit(ms);
            check.near(ports.first.chargeStepJ(), 60 * ms, "first fast port (J)");
            check.near(ports.second.chargeStepJ(), 60 * ms, "second fast port (J)");
        }
        AppMates::getTimeManager().setUnit(originalUnit);
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    chargingWaypoints(check);
    repeatedVisits(check);
    perVehiclePower(check);
    individualCommands(check);
    commands(check);
    occupancy(check);
    CSNodeNormal normal("000003", "11", nullptr);
    CSNodeFast fast("000019", "1111", nullptr);
    targetAndStop(check, normal);
    targetAndStop(check, fast);
    singleFastPort(check);
    fastService(check);
    explicitTargets(check);
    fastWaiting(check);
    waitAvailability(check);
    publishedWait(check);
    delayedInformation(check);
    routingProfiles(check);
    stationCosts(check);
    stationFinalists(check);
    zeroWeightAndUnavailable(check);
    fastPortControl(check);
    fastQuantities(check);
    evTypeGuard(check);
    return check.failures == 0 ? 0 : 1;
}

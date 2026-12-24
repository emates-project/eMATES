#include "charging_fixture.hpp"
#include "../CSNodeFast.hpp"
#include "../CSNodeNormal.hpp"
#include <array>

namespace
{
    using namespace charging_test;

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
        check.near(car.chargeStepJ(), 0, "explicit stop survives rating change");
        station.setOutPower(5);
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
            // Reading SOC() on this out-of-range sentinel would mutate another EV.
            ports.waiter.addBatteryRemain(12 * joulesPerKWh);
            checkService();
            check.near(ports.waiter.batteryRemain(), 51 * joulesPerKWh, "changed waiter");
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
    perVehiclePower(check);
    commands(check);
    occupancy(check);
    CSNodeNormal normal("000003", "11", nullptr);
    CSNodeFast fast("000019", "1111", nullptr);
    targetAndStop(check, normal);
    targetAndStop(check, fast);
    singleFastPort(check);
    fastService(check);
    explicitTargets(check);
    fastPortControl(check);
    return check.failures == 0 ? 0 : 1;
}

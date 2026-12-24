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

    void targetAndStop(Checks& check)
    {
        CSNodeNormal station("000003", "11", nullptr);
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

    void fastPortControl(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 2, 60);
        EV first, second;
        first.prepare(station, 50, 31);
        second.prepare(station, 50, 39);
        station.addEV(&first);
        station.addEV(&second);
        check.expect(first.isChargingInCS() && second.isChargingInCS(),
                     "both fast ports assigned");
        const auto originalUnit = AppMates::getTimeManager().unit();
        for (int ms : {100, 200})
        {
            AppMates::getTimeManager().setUnit(ms);
            check.near(first.chargeStepJ(), 60 * ms, "first fast port (J)");
            check.near(second.chargeStepJ(), 60 * ms, "second fast port (J)");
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
    targetAndStop(check);
    fastPortControl(check);
    return check.failures == 0 ? 0 : 1;
}

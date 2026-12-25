#include "charging_fixture.hpp"
#include "../VehicleEVEnergy.hpp"

using namespace charging_test;

namespace
{
    void checkWork(Checks& check)
    {
        VehicleEVBodyProperty body;
        body.setEVspec(1500, 50 * joulesPerKWh, 2.2, 0.3, 0.01, 0.9, 8);
        const auto step = [&](double accel, double grade, double unitMs) {
            return ev_energy::wheelWork(body, 0.01, accel, grade, unitMs);
        };
        const auto flat = step(1e-6, 0, 100);
        check.near(flat.rollingJ, 147.09975, "rolling over 1 m");
        check.near(flat.dragJ, 39.765, "drag at 10 m/s");
        check.near(flat.gradeJ, 0, "flat road");
        check.near(flat.inertiaJ, 1800, "acceleration at 1 m/s²");
        check.near(step(-1e-6, 0, 100).inertiaJ, -1800, "braking");
        check.near(ev_energy::wheelWork(body, 0, 1e-6, 10, 100).totalJ(), 0,
                   "no displacement");
        for (int unit : {100, 200})
        {
            for (int grade : {-10, 0, 10})
            {
                const double slope = grade / 100.0;
                // 100 m at 10 m/s. Resolve gravity using rise/run independently.
                const double expected = 100 * (39.765 + 1500 * 9.80665
                    * (0.01 + slope) / std::sqrt(1 + slope * slope));
                double work = 0;
                for (int t = 0; t < 10000; t += unit)
                {
                    work += step(0, grade, unit).totalJ();
                }
                check.near(work, expected, "constant-speed work over 100 m");
            }
        }
    }

    void checkBounds(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        EV car;
        const VehicleEV& observer = car;
        car.prepare(station, 50, 49);
        const auto gain = car.addBatteryRemain(2 * joulesPerKWh);
        check.near(car.batteryRemain(), 50 * joulesPerKWh, "clip before reading SoC");
        check.near(gain.deltaJ, joulesPerKWh, "accepted");
        check.near(gain.rejectedJ, joulesPerKWh, "excess");
        check.near(gain.unmetJ, 0, "no deficit");
        for (int i = 0; i < 3; ++i)
        {
            check.near(observer.SOC(), 1, "full");
            check.near(station.chargingTimeForRouting(&car), 0, "no charge required");
            check.near(observer.batteryRemain(), 50 * joulesPerKWh, "stable after reads");
        }
        car.prepare(station, 50, 1);
        const auto draw = car.addBatteryRemain(-2 * joulesPerKWh);
        check.near(car.batteryRemain(), 0, "depleted before reading SoC");
        check.near(draw.deltaJ, -joulesPerKWh, "discharged");
        check.near(draw.unmetJ, joulesPerKWh, "unmet demand");
        check.near(draw.rejectedJ, 0, "no excess");
        check.near(observer.SOC(), 0, "empty");
        check.near(observer.batteryRemain(), 0, "still depleted");
        check.near(observer.lastBatteryChange().unmetJ, joulesPerKWh, "deficit after reads");

        // Last 100 J of headroom, with 6,000 J available at the plug.
        car.addBatteryRemain(50 * joulesPerKWh - 100);
        car.setChargingInCS(true);
        check.expect(station.applyChargingStep(&car), "complete");
        check.near(car.chargingValue(), 100, "station excludes rejected energy");
        check.near(observer.SOC(), 1, "saturated");
    }
}

int main()
{
    AppMates app(3600000);
    initialize(app);
    Checks check;
    checkWork(check);
    checkBounds(check);
    return check.failures != 0;
}

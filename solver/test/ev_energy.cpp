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
}

int main()
{
    AppMates app(3600000);
    initialize(app);
    Checks check;
    checkWork(check);
    return check.failures != 0;
}

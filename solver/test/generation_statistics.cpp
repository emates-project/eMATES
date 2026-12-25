#include "../AppMates.hpp"
#include "../GeneratingTable.hpp"
#include "../RandomNumberGenerator.hpp"
#include "../RandomSeedManager.hpp"
#include <cmath>
#include <iostream>

// 道路の混雑と分けて1時間の発生予定台数を調べる．
// Count scheduled demand over one hour in isolation from road capacity.
int main()
{
    constexpr ulint hour = 3600000;
    constexpr int samples = 128;
    AppMates app(hour);
    app.getRandomSeedManager().setGlobalSeed(1);
    RandomNumberGenerator rng;
    bool passed = true;
    for (ulint step : {100, 200})
    {
        for (int rate : {300, 900, 1800})
        {
            double total = 0;
            unsigned int first = 0;
            for (int i = 0; i < samples; ++i)
            {
                rng.reset();
                if (i == 0)
                {
                    first = rng.seed();
                }
                GeneratingTableCell row(0);
                row.setValues(0, hour, rate, VehicleType(), {"000001", "000003"});
                bool pending = row.scheduleNext(false, rng);
                for (ulint now = step; now <= hour; now += step)
                {
                    while (pending && row.scheduledTime() <= now)
                    {
                        ++total;
                        pending = row.scheduleNext(false, rng);
                    }
                }
            }
            // 正規近似によるポアソン平均の99.9%信頼区間．
            // Approximate 99.9% confidence interval for the Poisson mean.
            const double mean = total / samples;
            const double margin = 3.29053 * std::sqrt(mean / samples);
            std::cout << "step=" << step << " rate=" << rate
                      << " seeds=" << first << ".." << rng.seed()
                      << " n=" << samples << " mean=" << mean
                      << " CI=[" << mean - margin << ", " << mean + margin << "]\n";
            passed = passed && std::abs(mean - rate) <= margin;
        }
    }
    return passed ? 0 : 1;
}

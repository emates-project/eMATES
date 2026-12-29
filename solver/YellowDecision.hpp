#ifndef EMATES_YELLOW_DECISION_HPP
#define EMATES_YELLOW_DECISION_HPP

#include <cmath>
#include <random>

// 黄信号で停止と通過の双方が可能な場合の通過確率。
// Conditional probability of proceeding when both actions are feasible.
namespace yellow
{
    inline double goProbability(double distance, double stopDistance, double beta)
    {
        const double x = beta * (distance - stopDistance); // beta [1/m]
        const double z = std::exp(-std::abs(x));
        return x >= 0 ? z / (1 + z) : 1 / (1 + z);
    }

    // 車両シードと初回判断時刻から、他の乱数列を進めずに抽選する。
    // Use a separate draw keyed by vehicle seed and first decision time [ms].
    inline double draw(unsigned seed, unsigned time)
    {
        std::seed_seq seq {seed, time, 0x59454c4cu};
        std::minstd_rand engine(seq);
        return std::generate_canonical<double, 32>(engine);
    }
}
#endif

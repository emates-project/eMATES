#pragma once

// ベンチマーク専用の翻訳単位でのみ有効。通常のソルバーには含めない。
// Only the dedicated benchmark compiles these hooks, never the installed solver.
#include "../VehicleEV.hpp"
#include <chrono>
#include <cstdint>

namespace cs_benchmark
{
    using Clock = std::chrono::steady_clock;
    struct Counters
    {
        std::uint64_t searches = 0;
        std::uint64_t trials = 0;
        std::uint64_t legs = 0;
        std::uint64_t hits = 0;
        std::uint64_t expansions = 0;
        std::uint64_t pops = 0;
        std::uint64_t reused = 0;
        bool shareArrivals = true;
        std::uint64_t linkCosts = 0;
        std::uint64_t loggingNs = 0;
        double tariff = 0;
    };
    extern thread_local Counters* counters;
    extern thread_local unsigned long long roadDraws;
    void record(const Intersection* target, const VehicleEV::ChargingRouteTrial& trial,
                const VehicleEV::CSCost& cost);
    inline std::uint64_t elapsedNs(Clock::time_point start)
    {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
            Clock::now() - start).count();
    }
}

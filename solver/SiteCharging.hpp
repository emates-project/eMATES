/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include "EVChargingCurve.hpp"
#include "SitePower.hpp"
#include <utility>

namespace site_power
{
    // 接続車の複製。電池側 J、kW、給電時間 s。実車への参照は保持しない。
    // Detached battery-side state in J, kW and s. No mutable vehicle state.
    struct Load
    {
        const ev_energy::ChargingCurve& curve;
        double capacityJ, startJ, targetJ, portKW, limitSeconds;
        double energyJ, seconds;

        bool finished() const { return energyJ >= targetJ || seconds >= limitSeconds; }
        double power() const
        {
            return finished() ? 0 : curve.powerKW(capacityJ, energyJ, portKW);
        }
        double boundary() const
        {
            return std::min(targetJ, curve.nextBoundaryJ(capacityJ, energyJ));
        }
    };

    // 受電上限の変更・完了・制限時間のうち最初の時刻まで進める。
    // Advance to the first acceptance change, completion or time limit.
    // A paused site with no future event returns infinity.
    inline double advance(const std::vector<Load*>& connected, double siteKW, double horizon)
    {
        std::vector<double> limits;
        limits.reserve(connected.size());
        for (const auto* load : connected) limits.push_back(load->power());
        const auto kw = allocate(std::move(limits), siteKW);
        double next = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < connected.size(); ++i)
        {
            if (!(kw[i] > 0)) continue;
            const auto& load = *connected[i];
            next = std::min(next, std::min(load.limitSeconds - load.seconds,
                (load.boundary() - load.energyJ) / (kw[i] * 1000)));
        }
        const double dt = std::min(next, horizon);
        if (!std::isfinite(dt) || !(dt > 0)) return dt;
        for (std::size_t i = 0; i < connected.size(); ++i)
        {
            if (!(kw[i] > 0)) continue;
            auto& load = *connected[i];
            const double end = load.boundary();
            const double watts = kw[i] * 1000;
            // 境界では丸め誤差で同じイベントを繰り返さない。
            // Land exactly on a reached breakpoint, avoiding zero-length events.
            load.energyJ = dt >= (end - load.energyJ) / watts
                ? end : std::min(end, load.energyJ + dt * watts);
            load.seconds = dt >= load.limitSeconds - load.seconds
                ? load.limitSeconds : load.seconds + dt;
        }
        return dt;
    }

    // 注目車の給電秒数。末尾の次車（index == size）の場合は待ち秒数。
    // Return service seconds for a job, or wait for the next arrival (index == size).
    // Future arrivals after this queue are unknown and are not simulated.
    inline double predict(std::vector<Load>& jobs, std::size_t index,
                          std::size_t ports, double siteKW, double tick)
    {
        const double never = std::numeric_limits<double>::infinity();
        if (ports == 0 || !(siteKW > 0) || !(tick > 0)) return never;
        std::vector<Load*> active;
        std::size_t next = 0;
        double now = 0;
        while (true)
        {
            while (active.size() < ports && next < jobs.size())
                active.push_back(&jobs[next++]);
            if (index == jobs.size() && active.size() < ports) return now;
            if (index < next && jobs[index].finished()) return jobs[index].seconds;

            // 完了した口の引継ぎは次の刻み。残る接続車は直ちに再配分。
            // Redistribute power immediately. Promote waiters on the next tick.
            const auto done = [](const Load* slot) { return slot->finished(); };
            if (std::any_of(active.begin(), active.end(), done))
            {
                const double boundary = std::ceil(now / tick - 1e-9) * tick;
                while (now < boundary)
                {
                    const double dt = advance(active, siteKW, boundary - now);
                    if (!(dt > 0)) return never;
                    now += dt;
                }
                active.erase(std::remove_if(active.begin(), active.end(), done), active.end());
                continue;
            }
            const double dt = advance(active, siteKW, never);
            if (!std::isfinite(dt) || !(dt > 0)) return never;
            now += dt;
        }
    }
}

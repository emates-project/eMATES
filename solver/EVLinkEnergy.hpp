/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_EV_LINK_ENERGY_HPP
#define EMATES_EV_LINK_ENERGY_HPP

#include "Config.hpp"
#include "VehicleType.hpp"
#include <algorithm>
#include <map>
#include <utility>
#include <vector>

// 1方向の単路と下流交差点での移動。未完了の走行は車両側で保持する。
// One directed section and its downstream movements. The EV owns unfinished legs.
class EVLinkEnergy
{
public:
    // A negative key distinguishes a section from a U-turn (difference zero).
    enum { SectionKey = -1 };
    using Key = std::pair<VehicleType, int>;

    struct Totals
    {
        double propulsionJ = 0;
        double auxiliaryJ = 0;
        double acceptedRegenJ = 0;
        double unmetJ = 0;
        double netJ = 0;

        void add(const Totals& part)
        {
            propulsionJ += part.propulsionJ;
            auxiliaryJ += part.auxiliaryJ;
            acceptedRegenJ += part.acceptedRegenJ;
            unmetJ += part.unmetJ;
            netJ += part.netJ;
        }
    };

    struct Stats
    {
        std::size_t count = 0;
        Totals totals;
        double meanJ = 0;
        double m2 = 0;

        void add(const Totals& sample)
        {
            totals.add(sample);
            const double delta = sample.netJ - meanJ;
            meanJ += delta / ++count;
            m2 += delta * (sample.netJ - meanJ);
        }

        double varianceJ2() const { return count ? m2 / count : 0; }
    };

    using Bins = std::map<Key, Stats>;
    struct Window
    {
        ulint startMs;
        ulint endMs;
        double travelMs; // Section time for the physical fallback, zero without traffic.
        Bins bins;
    };

    struct Estimate
    {
        enum class Basis { Physical, Blended, Observed };
        double joules;
        std::size_t samples;
        Basis basis;
    };

    // 判定中は確定済み窓のみ参照し、並列走行中の更新と分離する。
    // Parallel actors append to pending bins only. Lookups see closed windows only.
    void complete(const Key& key, const Totals& leg)
    {
#ifdef _OPENMP
#pragma omp critical(ev_link_energy)
#endif
        {
            _pending[key].add(leg);
        }
    }

    void close(ulint startMs, ulint endMs, double travelMs)
    {
        if (endMs <= startMs || (!_closed.empty() && endMs <= _closed.back().endMs)) return;
        // Keep just the first empty window following observations to expire stale data.
        if (_pending.empty() && !travelMs && (_closed.empty()
                || (_closed.back().bins.empty() && !_closed.back().travelMs))) return;
        _closed.push_back({startMs, endMs, travelMs, {}});
        _closed.back().bins.swap(_pending);
    }

    const Window* windowAt(ulint decisionMs) const
    {
        auto next = std::upper_bound(_closed.begin(), _closed.end(), decisionMs,
            [](ulint t, const Window& window) { return t < window.endMs; });
        return next == _closed.begin() ? nullptr : &*--next;
    }

    Stats at(ulint decisionMs, const Key& key) const
    {
        const auto* window = windowAt(decisionMs);
        if (!window) return {};
        const auto it = window->bins.find(key);
        return it == window->bins.end() ? Stats{} : it->second;
    }

    // 予測到着時刻ではなく判断時刻を基準にする。
    // Freeze the information horizon at the decision, never at the predicted arrival.
    Estimate estimate(ulint decisionMs, const Key& key, std::size_t threshold,
                      double physicalJ) const
    {
        const auto stats = at(decisionMs, key);
        using Basis = Estimate::Basis;
        if (!stats.count || !threshold) return {physicalJ, 0, Basis::Physical};
        if (stats.count >= threshold) return {stats.meanJ, stats.count, Basis::Observed};
        const double weight = static_cast<double>(stats.count) / threshold;
        return {physicalJ + weight * (stats.meanJ - physicalJ), stats.count, Basis::Blended};
    }

    const std::vector<Window>& closed() const { return _closed; }

    // シミュレーション終了時の出力専用。予測には使わない。
    // Reporting after the simulation only. Never used for forecasting.
    const Bins& unfinishedWindow() const { return _pending; }

private:
    Bins _pending;
    std::vector<Window> _closed;
};

#endif

/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace ev_energy
{
    // 電池側の受入量 [J] と実給電時間 [s]。給電不能時の予測時間は無限大。
    // Battery-side energy [J] and active time [s]. Infinity means no service.
    struct Charge
    {
        double joules, seconds;
    };

    // 車種ごとの下端を含む定出力区間。利用可能容量を基準とする。
    // Piecewise constant limits by type. Each lower bound is inclusive.
    struct ChargingCurve
    {
        bool add(double lowerSOC, double powerKW)
        {
            if (!(lowerSOC >= 0 && lowerSOC < 1 && powerKW > 0)
                || !std::isfinite(powerKW * 1000)
                || (_bands.empty() ? lowerSOC != 0 : lowerSOC <= _bands.back().lowerSOC))
                return false;
            _bands.push_back({lowerSOC, powerKW});
            return true;
        }

        double powerKW(double capacityJ, double energyJ, double portKW) const
        {
            if (!(portKW > 0) || !std::isfinite(portKW * 1000)
                || !(capacityJ > energyJ) || !std::isfinite(capacityJ)
                || !std::isfinite(energyJ)) return 0;
            return limit(index(capacityJ, energyJ), portKW);
        }

        // 次の上限変更点。最後の区間は利用可能容量まで。
        // Next power transition, or usable capacity for the last band.
        double nextBoundaryJ(double capacityJ, double energyJ) const
        {
            const auto next = index(capacityJ, energyJ) + 1;
            return next < _bands.size() ? _bands[next].lowerSOC * capacityJ : capacityJ;
        }

        // 予測は無制限、実給電は1刻み分。区間端を超える残り時間だけを次へ渡す。
        // Forecast with unlimited time or deliver one tick. Carry time across breakpoints.
        Charge integrate(double capacityJ, double startJ, double targetJ, double portKW,
                         double seconds = std::numeric_limits<double>::infinity()) const
        {
            const Charge unavailable {0, std::numeric_limits<double>::infinity()};
            if (!(capacityJ > 0 && std::isfinite(capacityJ) && std::isfinite(startJ)
                  && targetJ >= 0 && targetJ <= capacityJ && seconds >= 0))
                return unavailable;
            startJ = std::max(0.0, startJ);
            if (startJ >= targetJ || seconds == 0) return {0, 0};
            if (!(portKW > 0) || !std::isfinite(portKW * 1000)) return unavailable;

            double energyJ = startJ, elapsed = 0;
            for (auto i = index(capacityJ, startJ); energyJ < targetJ; ++i)
            {
                const double endJ = i + 1 < _bands.size()
                    ? std::min(targetJ, capacityJ * _bands[i + 1].lowerSOC) : targetJ;
                const double watts = limit(i, portKW) * 1000;
                const double duration = (endJ - energyJ) / watts;
                if (duration > seconds - elapsed)
                {
                    const double delta = (energyJ - startJ) + (seconds - elapsed) * watts;
                    return {std::min(endJ - startJ, delta), seconds};
                }
                elapsed += duration;
                energyJ = endJ;
            }
            return {targetJ - startJ, elapsed};
        }

    private:
        struct Band { double lowerSOC, kW; };
        std::vector<Band> _bands;

        std::size_t index(double capacityJ, double energyJ) const
        {
            std::size_t i = 0;
            while (i + 1 < _bands.size() && _bands[i + 1].lowerSOC * capacityJ <= energyJ)
                ++i;
            return i;
        }

        double limit(std::size_t i, double portKW) const
        {
            return _bands.empty() ? portKW : std::min(portKW, _bands[i].kW);
        }
    };

    // 未指定の車種には充電口の上限だけを適用する。
    // Unconfigured types use only the port limit.
    inline const ChargingCurve& acceptance(const ChargingCurve* curve)
    {
        static const ChargingCurve unrestricted;
        return curve ? *curve : unrestricted;
    }
}

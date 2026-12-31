/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace site_power
{
    // 全て電池側 [kW]。各車の実効上限まで均等に配り、余った枠を再配分する。
    // Max-min fair battery kW. A saturated port returns its unused share.
    inline std::vector<double> allocate(
        std::vector<double> limits, double siteKW = std::numeric_limits<double>::infinity())
    {
        for (double& kw : limits)
            if (!(kw > 0) || !std::isfinite(kw)) kw = 0;
        if (limits.empty() || siteKW == std::numeric_limits<double>::infinity()) return limits;
        double pool = std::max(0., siteKW);
        auto sorted = limits;
        std::sort(sorted.begin(), sorted.end());
        // 少ない要求から確定し、残り全員が等分を受け取れる所で止める。
        // Settle the smallest demands first, independently of connection order.
        for (std::size_t i = 0; i < sorted.size(); ++i)
        {
            const double share = pool / (sorted.size() - i);
            if (sorted[i] >= share)
            {
                for (double& kw : limits) kw = std::min(share, kw);
                break;
            }
            pool -= sorted[i];
        }
        return limits;
    }
}

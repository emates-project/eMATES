/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include "ChargingChoices.hpp"
#include <algorithm>
#include <cmath>
#include <string>

namespace charging_action
{
    using charging_choice::Kind;
    struct Plan
    {
        bool active = false;
        Kind kind = Kind::Direct;
        std::string station;
        double costYen = 0;
        // 域内の急速充電と組にした域外案。NONE は明示的な無充電、空は未選択。
        // Continuation paired with a local stop. NONE means skip, empty means unselected.
        std::string continuation;
        const char* name() const
        {
            if (!active) return "undecided";
            if (kind == Kind::Fast) return "local_fast";
            if (kind == Kind::External) return "external";
            if (kind == Kind::Destination) return "destination";
            return "no_charge";
        }
        bool skipsAdmission() const
        {
            return active && (kind == Kind::Direct || kind == Kind::External);
        }
    };

    // 終端不足は全ての補給を反映した後の値。時間は共通の出発時点から測る。
    // Apply terminal value only to the residual deficit after all planned charging.
    struct Rates
    {
        double yenPerSecond, yenPerKWh, overlapSeconds;
        double total(double localYen, double localSeconds, double activitySeconds,
                     double laterYen, double laterSeconds, double shortfallJ) const
        {
            const double seconds = localSeconds + laterSeconds
                + std::max(0., activitySeconds - overlapSeconds);
            if (!std::isfinite(seconds) || !std::isfinite(shortfallJ) || shortfallJ < 0)
                return charging_choice::maxCost;
            return localYen + laterYen + seconds * yenPerSecond
                 + shortfallJ * (yenPerKWh / 3.6e6);
        }
    };
}

/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_CHARGING_VISIT_HPP
#define EMATES_CHARGING_VISIT_HPP

#include "Config.hpp"
#include "ChargingQuantity.hpp"

class Intersection;

// 時刻0も有効。状態で未発生のイベントを区別する。
// Zero is a valid timestamp. The stage determines which events have happened.
struct ChargingVisit
{
    enum class Stage { Waiting, Charging, Charged, Restarted };
    struct Durations
    {
        ulint wait = 0;
        ulint service = 0;
        ulint dwell = 0;
    };

    ChargingVisit(const Intersection* cs, ulint now, double soc)
        : station(cs), entry(now), entrySOC(soc) {}

    const Intersection* station;
    ulint entry;
    ulint start = 0;
    ulint finish = 0;
    ulint restart = 0;
    double entrySOC;
    double finishSOC = 0;  // Stage::Charged 以降のみ有効 / Valid from Stage::Charged.
    Stage stage = Stage::Waiting;
    charging_quantity::Session quantity;

    // 構内で消去される場合は消去まで、打ち切り時は観測時点まで。
    // A destination stay ends at removal. A censored stay runs through observation.
    Durations durations(ulint observed) const
    {
        Durations result;
        const ulint end = stage == Stage::Restarted ? restart : observed;
        const ulint begin = stage == Stage::Waiting ? end : start;
        const ulint stop = stage < Stage::Charged ? end : finish;
        if (entry <= begin && begin <= stop && stop <= end && end <= observed)
        {
            result.wait = begin - entry;
            result.service = stop - begin;
            result.dwell = end - entry;
        }
        return result;
    }
};
#endif // EMATES_CHARGING_VISIT_HPP

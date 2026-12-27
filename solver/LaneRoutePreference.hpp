#ifndef EMATES_LANE_ROUTE_PREFERENCE_HPP
#define EMATES_LANE_ROUTE_PREFERENCE_HPP

#include "LocalLaneRouter.hpp"

// 目標までの必要変更回数を算定する。実際に移動できるかは別途判定する。
// Rank lanes by reachability and then distance. Gap acceptance is independent.
class LaneRoutePreference
{
    using Match = LocalLaneRouter::RouteMatch;
    using Position = LanePosition;

public:
    explicit LaneRoutePreference(Match center) : _best(center) {}

    // 近い車線から左右一対ずつ調べる。より良い経路が見つかれば true。
    // Examine both sides at each increasing depth. Return true on improvement.
    bool consider(Position::Type side, int depth, Match match)
    {
        const bool improved = match > _best;
        if (improved)
        {
            _best = match;
            _nearest = depth;
            _toward[Position::Left] = _toward[Position::Right] = false;
        }
        if (match == _best && depth == _nearest)
        {
            _toward[side] = true;
        }
        return improved;
    }

    bool reached() const { return _best == Match::Reached; }

    bool countChanges(const Match (&adjacent)[3], int (&changes)[3]) const
    {
        if (_best == Match::NoPath) return false;
        changes[Position::Center] = _nearest;
        for (const auto side : {Position::Left, Position::Right})
        {
            changes[side] = _nearest == 0
                ? (adjacent[side] == _best ? 0 : 1)
                : (_toward[side] ? _nearest - 1 : _nearest + 1);
        }
        return true;
    }

private:
    Match _best;
    int _nearest = 0;
    bool _toward[3] = {};
};

#endif

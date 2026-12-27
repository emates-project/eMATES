#include "../LaneRoutePreference.hpp"
#include <iostream>

int main()
{
    using Position = LanePosition;
    using Match = LocalLaneRouter::RouteMatch;
    const auto none = Match::NoPath;
    const auto fallback = Match::Fallback;
    const auto exact = Match::Reached;

    for (const auto side : {Position::Left, Position::Right})
    {
        const auto other = side == Position::Left ? Position::Right : Position::Left;
        const auto check = [=](Match center, Match neighbor, Match outer,
                               int currentCost, int sideCost, int otherCost) {
            LaneRoutePreference preference(center);
            Match lanes[3] = {none, center, none};
            lanes[side] = neighbor;
            preference.consider(side, 1, neighbor);
            preference.consider(other, 1, none);
            if (!preference.reached()) preference.consider(side, 2, outer);
            int changes[3] = {-1, -1, -1};
            const bool found = preference.countChanges(lanes, changes);
            return found == (currentCost >= 0)
                && changes[Position::Center] == currentCost
                && changes[side] == sideCost && changes[other] == otherCost;
        };
        if (!check(exact, fallback, none, 0, 1, 1)
            || !check(fallback, exact, none, 1, 0, 2)
            || !check(exact, exact, none, 0, 0, 1)
            || !check(fallback, fallback, none, 0, 0, 1)
            || !check(none, fallback, none, 1, 0, 2)
            || !check(none, none, none, -1, -1, -1)
            || !check(fallback, fallback, exact, 2, 1, 3))
        {
            std::cerr << "Wrong lane-change count toward side " << side << '\n';
            return 1;
        }
    }
    LaneRoutePreference tied(fallback);
    tied.consider(Position::Left, 1, exact);
    tied.consider(Position::Right, 1, exact);
    Match lanes[] = {exact, fallback, exact};
    int changes[3] = {};
    return tied.countChanges(lanes, changes) && changes[0] == 0
        && changes[1] == 1 && changes[2] == 0 ? 0 : 1;
}

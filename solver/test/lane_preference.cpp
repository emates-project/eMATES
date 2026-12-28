#include "../LaneRoutePreference.hpp"
#include "../LaneShiftWindow.hpp"
#include <iostream>

int main()
{
    // Entry then twelve longitudinal ticks before completion. The upper
    // bound must hold even at maximum acceleration for the whole shift.
    const LaneShiftWindow window(3.5, 10. / 3600., 100, 3.e-6);
    const double u = window.entrySpeed(7);
    if (!(u > 0 && u < 20. / 3600.) || !window.fits(7 - u * 100, u + .0003)
        || window.fits(7 - u * 100, u + .00031) || window.entrySpeed(1) != 0)
    {
        std::cerr << "Invalid entry speed bound\n";
        return 1;
    }
    double distance = 100;
    double v = 60. / 3600.;
    for (int tick = 0; distance > 0 && tick < 1000; ++tick)
    {
        const double w = std::min(v + .0003,
            LaneShiftWindow::approachSpeed(u, distance, 5.e-6, 100));
        if (w < v - .0005 - 1.e-12) return 1;
        distance -= 100 * w;
        v = w;
    }
    if (distance > 0 || v > u + 1.e-12) return 1;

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

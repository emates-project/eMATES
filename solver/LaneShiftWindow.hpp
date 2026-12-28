#ifndef EMATES_LANE_SHIFT_WINDOW_HPP
#define EMATES_LANE_SHIFT_WINDOW_HPP

#include <algorithm>
#include <cmath>

// 横移動を先に更新する。完了ステップの縦移動は残距離に含めない。
// Lateral motion precedes longitudinal motion. The completion tick itself
// may cross the boundary. Units are m, ms, m/ms and m/ms².
struct LaneShiftWindow
{
    LaneShiftWindow(double width, double lateral, double dt, double acceleration)
        : tick(dt), accel(acceleration),
          steps(width > 0 && lateral > 0 && dt > 0
                ? std::ceil(width / (lateral * dt)) - 1 : -1)
    {
    }

    bool fits(double room, double firstSpeed) const
    {
        const double travel = tick * steps
            * (firstSpeed + 0.5 * (steps - 1) * tick * accel);
        return steps >= 0 && std::isfinite(travel) && room > travel;
    }

    // 単路進入ステップの余りと、次のステップからの最大加速を含む。
    // Reserve a full entry tick of carry-over and bound all subsequent
    // accelerations. Zero means no positive speed can be certified here.
    double entrySpeed(double room, int moves = 1) const
    {
        if (!(steps > 0) || !std::isfinite(steps) || moves <= 0) return 0;
        // Each intermediate completion still consumes a forward step.
        const double ticks = (steps + 1) * moves;
        return std::max(0., (room - 1.e-9) / (ticks * tick)
                              - 0.5 * (ticks - 1) * tick * accel);
    }

    // x += w * dt の更新後も w² <= u² + 2b(d - w*dt) を保つ。
    // Preserve the braking envelope after this tick's advance at speed w.
    static double approachSpeed(double u, double distance, double brake, double dt)
    {
        const double delta = brake * dt;
        return std::max(u, std::sqrt(u * u + 2 * brake * distance + delta * delta) - delta);
    }

    double tick;
    double accel;
    double steps;
};

#endif

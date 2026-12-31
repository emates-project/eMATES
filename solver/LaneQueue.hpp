/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef __LANE_QUEUE_HPP__
#define __LANE_QUEUE_HPP__
#include "Config.hpp"
#include <map>
#include <string>

class Lane;

// 単路の1レーンで車体前端から最後尾後端までを計測する。
// Measure bumper-to-bumper queues on one section lane.
class LaneQueue
{
public:
    static constexpr double stopSpeed = 0.1 / 1000.; // [m/ms]
    static constexpr ulint dwell = 1000;              // [ms]

    struct Window
    {
        unsigned count = 0, maxCount = 0, excludedSteps = 0;
        double head = 0, tail = 0, maxLength = 0; // [m] from lane entrance
        ulint queuedMs = 0, blockedMs = 0, excludedMs = 0, boundaryExcludedMs = 0;
        bool valid = true;

        double length() const { return head - tail; }
    };

    void sample(Lane& lane, ulint dt);
    const Window& window() const { return _window; }
    // 集計境界で停止の判定を途切れさせない。
    // Keep stop histories across observation boundaries.
    void resetWindow() { _window = Window(); }

private:
    Window _window;
    std::map<std::string, ulint> _stops;
};
#endif

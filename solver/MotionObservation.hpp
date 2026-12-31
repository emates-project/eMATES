/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef MOTION_OBSERVATION_HPP
#define MOTION_OBSERVATION_HPP

#include "VirtualLeader.hpp"
#include <string>

class Lane;

// 1刻みの走行判断。各車で記録し、行動完了後に直列出力する。
// Per-car scratch record. Read after the action barrier, before the
// next perception clears the scene and destroys the virtual leaders.
struct MotionObservation
{
    enum class Bound { None, Front, Adjacent, Signal, Conflict, Merge };
    Bound bound = Bound::None;
    std::string source;
    const VirtualLeader* leader = nullptr; // minimum acceleration candidate
    const char* decision = "inactive"; // when no virtual leader wins
    const Lane* lane = nullptr; // before movement, null if not driving
    int turn = 0;             // local route, RD value
    double position = 0;       // m
    double speed = 0;          // m/ms
    double requested = 0;      // m/ms², after normal vehicle limits
    double applied = 0;        // m/ms
    bool limited = false;
    bool boundary = false;
    bool admissionRefused = false; // this tick only

    const char* boundName() const
    {
        switch (bound)
        {
        case Bound::Front: return "front";
        case Bound::Adjacent: return "adjacent";
        case Bound::Signal: return "signal";
        case Bound::Conflict: return "conflict";
        case Bound::Merge: return "merge";
        default: return "none";
        }
    }
};
#endif

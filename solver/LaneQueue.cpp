/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#include "LaneQueue.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "ODNode.hpp"
#include "VehicleEV.hpp"
#include <algorithm>
#include <cmath>

namespace
{
    constexpr double stopSpeed = 0.1 / 1000.; // [m/ms]
    constexpr ulint dwell = 1000;              // [ms]
    constexpr double maxGap = 5.;              // [m]
    constexpr double overlapTolerance = .1;   // [m], as in traffic-integrity

    bool aligned(const Vehicle& car)
    {
        return !car.decision()->isLaneChangeActive()
            && std::abs(car.location()->error()) <= 1.e-7;
    }

    // 車線変更先の仮想占有と構内待機・充電を路上の列に含めない。
    // Ignore shadow occupancy and station customers waiting or charging on site.
    bool onRoad(const Vehicle& car, const Lane& lane)
    {
        if (car.location()->lane() != &lane) return false;
        const auto* ev = dynamic_cast<const VehicleEV*>(&car);
        return !ev || (!ev->isWaiting() && !ev->isChargingInCS());
    }
}

void LaneQueue::sample(Lane& lane, ulint dt)
{
    std::map<std::string, ulint> stopped;
    auto isStopped = [&](const Vehicle& car) {
        if (std::abs(car.velocity()) > stopSpeed) return false;
        ulint& ms = stopped[car.id()];
        auto old = _stops.find(car.id());
        ms = dt + (old == _stops.end() ? 0 : old->second);
        return ms >= dwell;
    };

    Window& w = _window;
    w.count = 0;
    w.head = w.tail = 0;
    bool overlap = false, boundaryOverlap = false, blocked = false;
    double inside = 0, previousFront = 0, tail = 0;
    bool previousBoundary = false, previousAligned = false, first = true;
    unsigned count = 0, most = 0;

    // 上流から下流へ。移動車と大きな空隙で列を分け、最長の連続列だけを残す。
    // Scan upstream to downstream. A moving car or large gap breaks the queue.
    for (const auto* agent : lane.agents())
    {
        const auto* car = dynamic_cast<const Vehicle*>(agent);
        if (!car || !onRoad(*car, lane)) continue;
        const double rear = car->distance() - .5 * car->bodyLength();
        const double front = rear + car->bodyLength();
        const bool boundary = rear < 0 || front > lane.length();
        const double gap = rear - previousFront;
        const bool straight = aligned(*car);
        if (straight && !boundary) inside += car->bodyLength();
        if (previousAligned && straight && gap < -overlapTolerance)
        {
            if (boundary || previousBoundary) boundaryOverlap = true;
            else overlap = true;
        }
        const bool stoppedHere = straight && isStopped(*car);
        if (first)
        {
            // 交差点まで連続する停止列だけを閉塞とする。発地待ちは含めない。
            // Require physical spillback into the junction. Exclude origin queues.
            for (const auto* prev : lane.previousLanes())
            {
                const bool junction = dynamic_cast<const Intersection*>(prev->parent())
                    && !dynamic_cast<const ODNode*>(prev->parent());
                if (junction && stoppedHere && rear < 0) blocked = true;
                const auto* upstream = prev->headVehicle();
                if (!upstream || upstream->location()->nextLane() != &lane
                    || !onRoad(*upstream, *prev) || !aligned(*upstream)) continue;
                const double separation = rear + prev->length() - upstream->distance()
                    - .5 * upstream->bodyLength();
                if (straight && separation < -overlapTolerance) boundaryOverlap = true;
                if (junction && isStopped(*upstream) && stoppedHere && separation <= maxGap)
                    blocked = true;
            }
        }
        first = false;
        previousFront = front;
        previousAligned = straight;
        previousBoundary = boundary;
        if (!stoppedHere)
        {
            count = 0;
            continue;
        }
        if (!count || gap > maxGap)
        {
            tail = rear;
            count = 0;
        }
        ++count;
        most = std::max(most, count);
        if (front - tail >= w.length())
        {
            w.head = front;
            w.tail = tail;
            w.count = count;
        }
    }
    _stops.swap(stopped);

    // 占有が不整合な時間を正常な渋滞長や閉塞時間に加算しない。
    // Keep suspect occupancy out of the maxima and both duration totals.
    w.valid = !overlap && !boundaryOverlap && inside <= lane.length() + 1e-7;
    if (!w.valid)
    {
        ++w.excludedSteps;
        w.excludedMs += dt;
        if (boundaryOverlap) w.boundaryExcludedMs += dt;
        w.count = 0;
        w.head = w.tail = 0;
        return;
    }
    w.maxCount = std::max(w.maxCount, most);
    w.maxLength = std::max(w.maxLength, w.length());
    if (w.count) w.queuedMs += dt;
    if (blocked) w.blockedMs += dt;
}

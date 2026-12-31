/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#include "StopCauseWriter.hpp"
#include "../Lane.hpp"
#include "../LaneBundle.hpp"
#include "../LaneQueue.hpp"
#include "../MotionObservation.hpp"
#include <cmath>
#include <cstring>

StopCauseWriter::StopCauseWriter(std::ostream& out) : _out(out)
{
    _out << "vehicle_id,road_id,lane_id,start_ms,end_ms,duration_ms,cause\n";
}

StopCauseWriter::Cause StopCauseWriter::primary(const MotionObservation& m)
{
    // 受入拒否で停止した刻みだけ。走行中の即時転換には停止時間を付けない。
    // Only a stationary refusal counts. Never infer a wait from a full target.
    if (m.admissionRefused && m.applied == 0) return Cause::Admission;
    using Bound = MotionObservation::Bound;
    if (m.boundary) return Cause::Other;
    if (m.limited)
    {
        if (m.bound == Bound::Signal) return Cause::Signal;
        if (m.bound == Bound::Front || m.bound == Bound::Adjacent) return Cause::Following;
        return Cause::Other;
    }
    if (!m.leader)
    {
        if (!std::strcmp(m.decision, "start_hold") || !std::strcmp(m.decision, "entry_speed"))
            return Cause::Other;
        return Cause::Unknown;
    }
    switch (m.leader->vlType())
    {
    case VirtualLeader::SIGNAL_RED:
    case VirtualLeader::SIGNAL_REDBLINK_BEF:
    case VirtualLeader::SIGNAL_REDBLINK_AFT:
    case VirtualLeader::SIGNAL_YELLOWBLINK:
        return Cause::Signal;
    case VirtualLeader::VEHICLE_FRONT:
    case VirtualLeader::LC_ADJ_LEADER:
        return Cause::Following;
    default:
        return Cause::Other;
    }
}

void StopCauseWriter::sample(
    const std::string& id, const MotionObservation& m, ulint end, ulint dt)
{
    // No driving lane for on-site service or queuing. Missing ticks expire in endStep.
    if (!m.lane || std::abs(m.applied) > LaneQueue::stopSpeed) return;
    auto& stop = _active[id];
    auto& parts = stop.parts;
    const auto& road = m.lane->parent()->id();
    const auto& lane = m.lane->id();
    const Cause cause = primary(m);
    if (!parts.empty() && parts.back().end != end - dt)
    {
        emit(id, stop, true);
        stop.duration = 0;
    }
    if (parts.empty() || parts.back().road != road || parts.back().lane != lane
        || parts.back().cause != cause)
        parts.push_back({road, lane, cause, end - dt, end});
    else
        parts.back().end = end;
    stop.duration += dt;
    if (parts.size() > 1 && stop.duration >= LaneQueue::dwell) emit(id, stop, false);
}

void StopCauseWriter::emit(const std::string& id, Stop& stop, bool close)
{
    auto& parts = stop.parts;
    const auto last = close ? parts.end() : parts.end() - 1;
    if (stop.duration >= LaneQueue::dwell)
    {
        static const char* names[] = {"admission", "signal", "following", "other", "unknown"};
        for (auto it = parts.begin(); it != last; ++it)
        {
            _out << id << ',' << it->road << ',' << it->lane << ',' << it->begin << ','
                 << it->end << ',' << it->end - it->begin << ','
                 << names[static_cast<int>(it->cause)] << '\n';
        }
    }
    parts.erase(parts.begin(), last);
}

void StopCauseWriter::endStep(ulint end)
{
    for (auto it = _active.begin(); it != _active.end(); )
    {
        if (it->second.parts.back().end == end) ++it;
        else
        {
            emit(it->first, it->second, true);
            it = _active.erase(it);
        }
    }
}

void StopCauseWriter::finish()
{
    for (auto& entry : _active) emit(entry.first, entry.second, true);
    _active.clear();
}

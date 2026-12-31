/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef STOP_CAUSE_WRITER_HPP
#define STOP_CAUSE_WRITER_HPP

#include "../Config.hpp"
#include <map>
#include <ostream>
#include <string>
#include <vector>

struct MotionObservation;

// 車両ごとの連続停止を認定し、車線や理由の変化で内訳を分割する。
// Qualify each uninterrupted stop once. Split its time by lane and cause.
class StopCauseWriter
{
public:
    explicit StopCauseWriter(std::ostream& out);
    void sample(const std::string& id, const MotionObservation& m, ulint end, ulint dt);
    void endStep(ulint end);
    void finish();

private:
    enum class Cause { Admission, Signal, Following, Other, Unknown };
    static Cause primary(const MotionObservation& m);

    struct Part
    {
        std::string road, lane;
        Cause cause;
        ulint begin, end;
    };
    struct Stop
    {
        ulint duration = 0;
        std::vector<Part> parts;
    };
    // Only keep the initial dwell window and the unfinished part.
    void emit(const std::string& id, Stop& stop, bool close);
    std::map<std::string, Stop> _active;
    std::ostream& _out;
};
#endif

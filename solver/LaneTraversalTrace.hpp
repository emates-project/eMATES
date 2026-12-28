#ifndef EMATES_LANE_TRAVERSAL_TRACE_HPP
#define EMATES_LANE_TRAVERSAL_TRACE_HPP

#include <cstddef>
#include <cstring>
#include <map>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

// 車両単位で記録し、退出時または計算終了時に照合する。経路選択には使わない。
// Keep observations on the owning vehicle. Reconcile at removal or shutdown.
class LaneTraversalTrace
{
    using size_t = std::size_t;
    using Time = unsigned long long;
    struct Request
    {
        Time first, last;
        std::string lane, target, planned, station;
        bool mandatory;
        bool started, finished, aborted;
        unsigned gaps, deferred, unavailable;
    };
    struct Passage
    {
        Time time;
        std::string from, via, lane, station;
        int gate;
        size_t visits;
        std::vector<Request> requests;
        const char* recovery;
    };
    std::vector<Passage> _path;

public:
    void enter(Time time, const std::string& from, const std::string& via,
               const std::string& lane, const std::string& station, int gate, size_t visits)
    {
        _path.push_back({time, from, via, lane, station, gate, visits, {}, "none"});
    }

    void request(Time time, const std::string& lane, const std::string& target,
                 const std::string& planned, const std::string& station, bool mandatory)
    {
        if (_path.empty()) return;
        auto& requests = _path.back().requests;
        if (!requests.empty())
        {
            auto& last = requests.back();
            if (!last.started && last.lane == lane && last.target == target
                && last.planned == planned && last.mandatory == mandatory
                && last.station == station)
            {
                last.last = time;
                return;
            }
        }
        requests.push_back({time, time, lane, target, planned, station, mandatory,
                            false, false, false, 0, 0, 0});
    }

    void change(const char* event)
    {
        if (_path.empty() || _path.back().requests.empty()) return;
        auto& req = _path.back().requests.back();
        if (!std::strcmp(event, "start")) req.started = true;
        else if (!std::strcmp(event, "finish")) req.finished = true;
        else if (!std::strcmp(event, "abort")) req.aborted = true;
        else if (!std::strcmp(event, "defer")) ++req.deferred;
        else if (!std::strcmp(event, "gap")) ++req.gaps;
        else if (!std::strcmp(event, "unavailable")) ++req.unavailable;
    }

    // 流出後、実際の単路から行った再探索だけを直前の交差点に対応付ける。
    // Associate a search from the actual outgoing link with the preceding approach.
    void search(Time time, const std::string& from, const std::string& via, bool found)
    {
        if (_path.size() < 2) return;
        const auto& current = _path.back();
        if (current.time == time && current.from == from && current.via == via)
            _path[_path.size() - 2].recovery = found ? "found" : "failed";
    }

    void write(std::ostream& out, const std::string& vehicle, const std::string& goal,
               const std::string& exit) const
    {
        struct Previous { size_t index; bool missed; };
        std::map<std::pair<std::string, std::string>, Previous> seen;
        for (size_t i = 0; i < _path.size(); ++i)
        {
            const auto& link = _path[i];
            const auto* next = i + 1 < _path.size() ? &_path[i + 1] : nullptr;
            const std::string actual = next && next->from == link.via ? next->via : "-";
            bool missed = false;
            for (size_t j = 0; j < link.requests.size(); ++j)
            {
                const auto& r = link.requests[j];
                const bool changed = next && (next->visits != link.visits
                                              || next->station != r.station);
                const bool wrong = actual != "-" && r.planned != "-" && actual != r.planned;
                // 次の要求で置き換えられたものや、開始済みの変更を未開始に含めない。
                // Only the last outstanding mandatory request can be a missed start.
                const bool miss = j + 1 == link.requests.size() && r.mandatory
                    && !r.started && !r.aborted && !changed && wrong;
                missed |= miss;
                out << "lane_opportunity vehicle=" << vehicle << " order=" << i + 1
                    << " number=" << j + 1 << " from=" << link.from << " via=" << link.via
                    << " time_ms=" << r.first << " last_ms=" << r.last
                    << " lane=" << r.lane << " target=" << r.target
                    << " mandatory=" << r.mandatory << " planned=" << r.planned
                    << " actual=" << actual << " gap_waits=" << r.gaps
                    << " deferred=" << r.deferred << " unavailable=" << r.unavailable
                    << " charging_changed=" << changed
                    << " state=" << (r.aborted ? "aborted" : r.finished ? "finished"
                                      : r.started ? "active" : "unstarted")
                    << " missed=" << miss << " recovery=" << link.recovery << '\n';
            }
            const auto key = std::make_pair(link.from, link.via);
            out << "lane_traversal vehicle=" << vehicle << " order=" << i + 1
                << " time_ms=" << link.time << " from=" << link.from << " via=" << link.via
                << " lane=" << link.lane << " actual=" << actual << " missed=" << missed
                << " gate_index=" << link.gate << " visits=" << link.visits
                << " recovery=" << link.recovery << " goal=" << goal << " exit=" << exit;
            const auto previous = seen.find(key);
            if (previous != seen.end())
            {
                const auto& prev = previous->second;
                const auto& first = _path[prev.index];
                out << " repeat_of=" << prev.index + 1
                    << " return_ms=" << link.time - first.time
                    << " context=" << (link.visits != first.visits ? "charging"
                        : link.gate != first.gate ? "waypoint"
                        : prev.missed ? "missed_shift" : "other");
            }
            out << '\n';
            seen[key] = {i, missed};
        }
    }
};

#endif

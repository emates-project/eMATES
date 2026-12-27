/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include "EVRouteForecast.hpp"
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <queue>
#include <tuple>
#include <unordered_map>

namespace ev_energy
{
    // 1回の代替探索が所有する到着状態。物理的な進入方向は Node で区別する。
    // One trial owns all labels. Node identifies a directed physical approach.
    template<class Node>
    class RouteLabels
    {
    public:
        struct Arrival
        {
            Node node;
            EVRouteForecast::State state;
            double cost; // 停止線までの費用、通過費用を含む / Stop-line cost including passes
            unsigned int passes;
            double passage;
            std::size_t parent;
        };

        // 組合せ爆発時の上限。上限による打ち切りは到達不能を意味しない。
        // Bound storage per trial. Hitting this limit cannot prove infeasibility.
        explicit RouteLabels(std::size_t limit = 65536) : _limit(limit) {}
        static std::size_t none() { return std::numeric_limits<std::size_t>::max(); }
        bool truncated() const { return _truncated; }
        const Arrival& operator[](std::size_t index) const { return _labels[index].arrival; }

        std::size_t offer(const Arrival& a, double priority)
        {
            const auto& s = a.state;
            if (_contains(a.parent, s.nextGate, a.node))
            {
                return none();
            }
            // 速度規制は時刻、駆動効率はSoC、交差点内の消費は進入速度に依存。
            // Compare only future-equivalent states. Time affects limits, SoC affects
            // efficiency, and approach speed affects the upcoming junction crossing.
            const Key key(s.nextGate, s.servedHere, s.timeMs, s.budget.remainingJ, s.speed);
            auto& arrivals = _frontier[a.node];
            const auto range = arrivals.equal_range(key);
            for (auto it = range.first; it != range.second; ++it)
            {
                if (_dominates((*this)[it->second], a))
                {
                    return none();
                }
            }
            if (_labels.size() >= _limit)
            {
                _truncated = true;
                return none();
            }
            for (auto it = range.first; it != range.second;)
            {
                if (_dominates(a, (*this)[it->second]))
                {
                    _labels[it->second].active = false;
                    it = arrivals.erase(it);
                }
                else
                {
                    ++it;
                }
            }
            const auto index = _labels.size();
            _labels.push_back({a, true});
            arrivals.emplace(key, index);
            _queue.emplace(priority, index);
            return index;
        }

        std::size_t pop()
        {
            while (!_queue.empty())
            {
                const auto index = _queue.top().second;
                _queue.pop();
                // 復元用の添字は保持し、置き換え済みのキュー要素だけを飛ばす。
                // Keep predecessor indices valid, skipping superseded queue entries.
                if (_labels[index].active)
                {
                    return index;
                }
            }
            return none();
        }

    private:
        // 同じ経由地区間で進入方向を繰り返す周回を除外する。
        // Exclude repeated directed approaches within a leg, not across waypoints.
        bool _contains(std::size_t i, std::size_t gate, Node node) const
        {
            while (i != none())
            {
                const auto& a = (*this)[i];
                if (a.state.nextGate != gate) break;
                if (a.node == node) return true;
                i = a.parent;
            }
            return false;
        }

        bool _dominates(const Arrival& a, const Arrival& b) const
        {
            if (a.cost > b.cost) return false;
            // a の既訪問集合が b の部分集合なら b の後続をすべて選べる。
            // Only a subset of b's visited approaches leaves every continuation open.
            const auto gate = a.state.nextGate;
            for (auto i = a.parent; i != none() && i != b.parent; i = (*this)[i].parent)
            {
                const auto& step = (*this)[i];
                if (step.state.nextGate != gate) break;
                if (!_contains(b.parent, gate, step.node)) return false;
            }
            return true;
        }

        struct Stored { Arrival arrival; bool active; };
        using Key = std::tuple<std::size_t, bool, double, double, double>;
        using Entry = std::pair<double, std::size_t>;
        const std::size_t _limit;
        bool _truncated = false;
        std::deque<Stored> _labels;
        std::unordered_map<Node, std::multimap<Key, std::size_t>> _frontier;
        std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> _queue;
    };
}

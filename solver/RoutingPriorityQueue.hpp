#pragma once

#include <cstddef>
#include <queue>

// A* は推定総費用、Dijkstra は現在地までの実費用を登録する。
// A* queues the estimated total, Dijkstra the cost to reach the node.
// Compare only insertion-time values, with FIFO ties.
template <class Status>
class RoutingPriorityQueue
{
public:
    void push(Status* node)
    {
        node->_queueTicket = ++_lastTicket;
        _entries.push({node->_queuePriority(), node->_queueTicket, node});
    }

    Status* pop()
    {
        // 改善前の登録や上位層に委譲したノードを、ゴール判定・展開前に除外する。
        // Skip superseded and delegated entries before goal checks or random draws.
        while (!_entries.empty())
        {
            const Entry entry = _entries.top();
            _entries.pop();
            if (entry.ticket == entry.node->_queueTicket
                && entry.node->label() == Status::NodeLabel::LABELED)
            {
                return entry.node;
            }
        }
        return nullptr;
    }

private:
    struct Entry
    {
        double priority;
        std::size_t ticket;
        Status* node;

        bool operator<(const Entry& other) const
        {
            return priority == other.priority ? ticket > other.ticket
                                               : priority > other.priority;
        }
    };
    std::priority_queue<Entry> _entries;
    std::size_t _lastTicket = 0;
};

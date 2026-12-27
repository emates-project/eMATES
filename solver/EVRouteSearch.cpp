/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "EVRouteForecast.hpp"
#include "CSNodeFast.hpp"
#include "RoutingLink.hpp"
#include "Section.hpp"
#include <functional>
#include <limits>
#include <queue>
#include <set>
#include <tuple>

using namespace std;

const char* VehicleEV::ChargingRouteTrial::alternativeResult() const
{
    switch (alternatives)
    {
    case Alternatives::Found:      return "found";
    case Alternatives::Exhausted:  return "exhausted";
    case Alternatives::Incomplete: return "incomplete";
    default:                       return "not_tried";
    }
}

namespace
{
    // 単路の下流端での累積値。通過費用は経路費用の内数。
    // Totals at the stop line. Weighted passage costs are included in cost.
    struct Arrival
    {
        const RoutingNode* node;
        EVRouteForecast::State state;
        double cost;
        unsigned int passes;
        double passage;
        size_t parent;
    };

    const Intersection* downstream(const RoutingNode* node)
    {
        return node->section()->intersection(node->isUp());
    }
}

void EVRouteForecast::findAlternative(
    RouterBase& router, RouterBase::TrialDraws& draws, const Intersection* rear,
    const Intersection* target, VehicleEV::ChargingRouteTrial& result) const
{
    using Scope = VehicleEV::ChargingRouteTrial::Alternatives;
    result.alternatives = Scope::Exhausted;
    const auto* front = _gates.front();
    router._trialDraws = &draws;
    router._findStartNode(rear, front);
    const auto* start = router._startNode;
    State initialState = initial();
    const Section* failed = nullptr;
    if (advance(initialState, nullptr, rear, front, failed) != Status::Valid)
    {
        // 流出単路の未走行分はどの経路でも共通。
        // No alternative can bypass the remaining part of the current section.
        router._resetStatus();
        return;
    }

    const double travelled = _ev.location()->section() == start->section()
        ? _ev.location()->distanceFromInflowBorder() : 0;
    const double fraction = 1.0 - min(1.0, max(0.0, travelled / start->section()->length()));
    const size_t none = numeric_limits<size_t>::max();
    vector<Arrival> labels;
    using Entry = pair<double, size_t>;
    priority_queue<Entry, vector<Entry>, greater<Entry>> pending;
    set<tuple<const RoutingNode*, size_t, bool>> visited;
    auto enqueue = [&](const Arrival& a) {
        pending.emplace(a.cost, labels.size());
        labels.push_back(a);
    };
    enqueue({start, initialState, fraction * router._sectionCost(start->section(), start->isUp()),
             0, 0, none});
    const Section* unknown = nullptr;
    while (!pending.empty())
    {
        const size_t index = pending.top().second;
        pending.pop();
        const auto current = labels[index];
        const auto* node = current.node;
        const auto& state = current.state;
        if (state.nextGate == _gates.size())
        {
            // 採用した1本だけを復元し、充電地点と終点の内訳を分ける。
            // Reconstruct one proposal, preserving both station and destination totals.
            vector<const Intersection*> path;
            for (size_t i = index; i != none; i = labels[i].parent)
            {
                const auto& step = labels[i];
                path.push_back(downstream(step.node));
                if (step.state.servedHere)
                {
                    result.costToTarget = step.cost;
                    result.passesToTarget = step.passes;
                    result.passCostToTarget = step.passage;
                }
            }
            reverse(path.begin(), path.end());
            result.route.addIntersection(rear);
            result.route.addIntersections(path, current.cost);
            result.route.setIsValid(true);
            result.status = Status::Valid;
            result.alternatives = Scope::Found;
            result.failedSection = nullptr;
            result.target = target;
            result.gates = _gates;
            result.passesToGoal = current.passes;
            result.passCostToGoal = current.passage;
            break;
        }
        if (!visited.emplace(node, state.nextGate, state.servedHere).second)
        {
            // 未展開の到着状態があれば到達不能とは断定しない。
            // A skipped arrival leaves the search inconclusive.
            result.alternatives = Scope::Incomplete;
            continue;
        }

        const auto* previous = node->section()->intersection(!node->isUp());
        const auto* via = downstream(node);
        const auto* station = dynamic_cast<const CSNodeFast*>(via);
        router._startNode = node;
        router._leavingChargingStop = state.servedHere && station;
        if (router._leavingChargingStop && station->deadend())
        {
            // 仮想進入はリンク選択だけに使用。走行電力は実際の進入を使う。
            // Reverse only for routing. The forecast uses the real incoming road.
            const auto* reverse = station->nextAnother(previous);
            if (!reverse || !station->hasValidPath(reverse, previous))
            {
                continue;
            }
            router._findStartNode(reverse, via);
        }
        const auto* approach = router._startNode;
        const double overlap = router._sectionCost(approach->section(), approach->isUp());
        for (const auto* link : approach->outLinks())
        {
            // 途中の残量を検査するため、縮約リンクは使わない。
            // Only physical links expose all intermediate energy constraints.
            const auto* next = link->endNode();
            if (next->networkRank() != 0 || !next->permitsPassing(*router._vehicleType)
                || next->probability(*router._vehicleType) <= 0
                || next->section()->entryRestriction(previous, via, *router._vehicleType)
                || !router._passesTraversalChecks(approach, link))
            {
                continue;
            }
            const auto* to = downstream(next);
            // 車両は選択した施設への最初の到着で入庫する。
            // Never pass the selected station before its mandatory service visit.
            if (to == target && state.nextGate < _service)
            {
                continue;
            }
            if (to == _gates[state.nextGate])
            {
                router._findGoalNodes(to, _gates, state.nextGate - 1);
                if (!router._canAcceptGoal(next))
                {
                    continue;
                }
            }
            Arrival child = current;
            const auto status = advance(child.state, previous, via, to, failed);
            if (status != Status::Valid)
            {
                if (status == Status::MissingForecast && !unknown)
                {
                    unknown = failed;
                }
                continue;
            }
            child.node = next;
            child.parent = index;
            child.cost += router._linkCost(link) - overlap
                          + router._sectionCost(next->section(), next->isUp());
            if (!isfinite(child.cost))
            {
                result.alternatives = Scope::Incomplete;
                continue;
            }
            if (station && !state.servedHere)
            {
                ++child.passes;
                child.passage += router._passageCost(station);
            }
            enqueue(child);
        }
    }
    if (!result.valid() && unknown)
    {
        result.status = Status::MissingForecast;
        result.failedSection = unknown;
        result.alternatives = Scope::Incomplete;
    }
    router._resetStatus();
}

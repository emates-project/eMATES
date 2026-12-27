/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "EVRouteLabels.hpp"
#include "CSNodeFast.hpp"
#include "RoutingLink.hpp"
#include "Section.hpp"
#include <algorithm>
#include <map>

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
    using Labels = ev_energy::RouteLabels<const RoutingNode*>;
    using Arrival = Labels::Arrival;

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
    using Visit = VehicleEV::ChargingRouteTrial::Visit;
    Visit initialVisit;
    if (advance(initialState, nullptr, rear, front, failed, &initialVisit) != Status::Valid)
    {
        // 流出単路の未走行分はどの経路でも共通。
        // No alternative can bypass the remaining part of the current section.
        router._resetStatus();
        return;
    }

    const double travelled = _ev.location()->section() == start->section()
        ? _ev.location()->distanceFromInflowBorder() : 0;
    const double fraction = 1.0 - min(1.0, max(0.0, travelled / start->section()->length()));
    const bool direct = target == _gates.back();
    const auto* stop = dynamic_cast<const CSNodeFast*>(target);
    // 通常は単路上流端までの費用が残りの下界。終端では単路全体を加える。
    // Use cost to the upstream boundary as a lower bound and full cost at a goal.
    const bool bounded = all_of(
        begin(router._weights), end(router._weights), [](double w) { return w >= 0; });
    // 行き止まり型CSの出発時には仮想進入分を引くため、その最大額を見込む。
    // A dead-end departure subtracts a virtual approach. Bound that discount once.
    double reversal = 0;
    if (bounded && !direct && stop && stop->deadend())
    {
        for (int i = 0; i < stop->numNexts(); ++i)
        {
            if (!stop->numIn(i)) continue;
            const auto* section = stop->nextSection(i);
            reversal = max(reversal, router._sectionCost(section, section->isUp(stop->next(i), stop)));
        }
    }
    Labels labels;
    const auto none = Labels::none();
    // 到着したラベルにだけ予測値を保持し、最終経路の訪問を復元する。
    // Only service labels need a visit record. Restore the winning path's visit.
    std::map<size_t, Visit> visits;
    auto enqueue = [&](const Arrival& a, const Visit& visit) {
        double priority = a.cost;
        if (a.state.nextGate != _gates.size())
        {
            const auto* road = a.node->section();
            const double discount = a.state.nextGate <= _service || a.state.servedHere
                ? reversal : 0;
            priority = bounded ? a.cost - router._sectionCost(road, a.node->isUp()) - discount
                               : -numeric_limits<double>::infinity();
        }
        const auto index = labels.offer(a, priority);
        if (index != none && visit.approach) visits.emplace(index, visit);
    };
    enqueue({start, initialState, fraction * router._sectionCost(start->section(), start->isUp()),
             0, 0, none}, initialVisit);
    const Section* unknown = nullptr;
    for (size_t index = labels.pop(); index != none; index = labels.pop())
    {
        const auto& current = labels[index];
        const auto* node = current.node;
        const auto& state = current.state;
        if (state.nextGate == _gates.size())
        {
            // 同じ出口でも、進入方向・時刻・残量によって域外案の可否が変わる。
            // Another arrival label can still match the chosen continuation.
            const auto status = finish(
                state, node->section()->intersection(!node->isUp()), downstream(node), &result);
            if (status != Status::Valid)
            {
                result.status = status;
                result.failedSection = nullptr;
                continue;
            }
            // 採用した1本だけを復元し、充電地点と終点の内訳を分ける。
            // Reconstruct one proposal, preserving both station and destination totals.
            vector<const Intersection*> path;
            for (size_t i = index; i != none; i = labels[i].parent)
            {
                const auto& step = labels[i];
                path.push_back(downstream(step.node));
                if (step.state.servedHere || (direct && i == index))
                {
                    result.visit = visits.at(i);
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
            if (to == target && state.nextGate < (direct ? _gates.size() - 1 : _service))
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
            Visit visit;
            const auto status = advance(child.state, previous, via, to, failed, &visit);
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
            enqueue(child, visit);
        }
    }
    if (!result.valid() && labels.truncated())
    {
        result.alternatives = Scope::Incomplete;
    }
    if (!result.valid() && unknown)
    {
        result.status = Status::MissingForecast;
        result.failedSection = unknown;
        result.alternatives = Scope::Incomplete;
    }
    router._resetStatus();
}

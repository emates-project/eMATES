/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file LocalLaneRouter.cpp
 */
#include "LocalLaneRouter.hpp"
#include "AppMates.hpp"
#include "GVManager.hpp"
#include "LaneRoutePreference.hpp"
#include "LaneShiftWindow.hpp"
#include "TimeManager.hpp"
#include "CSNodeFast.hpp" // [EV]
#include "CSNodeNormal.hpp" // [EV]
#include "CustomMessage.hpp"
#include "Lane.hpp"
#include "LaneInSection.hpp"
#include "RelativeDirection.hpp"
#include "ObjectInLane.hpp"
#include "Vehicle.hpp"
#include "VehicleDecision.hpp"
#include "VehicleLocation.hpp"
#include "Signal.hpp"
#include "RandomNumberGenerator.hpp"
#include <algorithm>
#include <deque>
#include <cfloat>
#include <cmath>
#include <iterator>
#include <sstream>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#ifdef INCLUDE_TRAMS
#include "tram/VehicleTram.hpp"
#include "tram/TramLaneInIntersection.hpp"
#include "tram/TramLaneInSection.hpp"
#endif //INCLUDE_TRAMS


using namespace std;
using LP = LanePosition;

namespace
{
// 次の横移動を開始できる最後の位置と、一連の移動に残る最小余裕 [m]。
// Latest start on this lane and minimum slack across the remaining moves [m].
struct Preparation
{
    int changes = 0;
    double latest = DBL_MAX;
    double slack = DBL_MAX;
    bool queued = false;
};

// 入口側の低速・減速車の後端までを見込む。実行時の車間判定とは独立。
// Only plan up to the rear of a slow or braking tail. Actual gaps are
// still checked by VehicleLaneChangeDeterminer at the time of the move.
double clearLength(const Lane* lane, double creep)
{
    const auto* tail = lane->tailAgent();
    if (tail && (tail->velocity() < creep || tail->accel() < 0))
    {
        return max(0.0, tail->distance() - tail->bodyLength() / 2);
    }
    return lane->length();
}

// 実際の接続だけをたどる。横移動や乱数消費はない。
// Test connector reachability without lateral movement or random draws.
bool feeds(const Lane* current, const Section* approach, const Intersection* junction,
           const vector<const Lane*>& entries)
{
    vector<const Lane*> pending(entries);
    unordered_set<const Lane*> seen;
    size_t remaining = 512;
    while (!pending.empty() && remaining-- > 0)
    {
        const auto* lane = pending.back();
        pending.pop_back();
        for (const auto* prev : lane->previousLanes())
        {
            if (prev == current) return true;
            if ((prev->parent() == approach || prev->parent() == junction)
                && seen.insert(prev).second)
            {
                pending.push_back(prev);
            }
        }
    }
    return false;
}

// 単路内に分岐があっても、その先の交差点を参照する。
// Internal splits may precede the junction on this approach.
bool canEnterDirectly(const Vehicle& vehicle, const vector<const Lane*>& entries)
{
    const auto* current = vehicle.location()->lane();
    const auto* approach = vehicle.location()->section();
    const auto* junction = approach->intersection(approach->isUp(current));
    return feeds(current, approach, junction, entries);
}

// 接続はコスト0、横移動は1として、次の交差点を通れる車線から逆探索する。
// Reverse 0-1 search. Follow connectors at zero cost and count each side move.
vector<const Lane*> preparedEntries(
    const Vehicle& vehicle, const Section* section, const Intersection* via,
    const vector<const Lane*>& entries, const vector<const Lane*>& goals,
    size_t depth)
{
    const auto& gv = AppMates::getGVManager();
    // 停止中も下流の制限速度を使う。速度情報がなければ横移動を先送りしない。
    // Plan at the downstream speed limit even when stopped. Missing speeds
    // do not justify postponing a maneuver.
    const double speed = entries.front()->speedLimit() / 3.6;
    const double lateral = gv.getNumeric("ERROR_VELOCITY") / 3.6;
    const double creep = gv.getNumeric("VELOCITY_CREEP") / 3600;
    const double distance = speed > 0 && lateral > 0 && section->laneWidth() > 0
        ? speed * (section->laneWidth() / lateral
                   + max(0.0, gv.getNumeric("REACTION_TIME_VEHICLE"))
                   + gv.getNumeric("LANE_LOOKAHEAD_GAP_SECONDS"))
        : 0;
    const double move = std::isfinite(distance) ? distance : 0;
    unordered_map<const Lane*, Preparation> plans;
    deque<const Lane*> pending(goals.begin(), goals.end());
    for (const auto* goal : goals)
    {
        plans.emplace(goal, Preparation{});
    }
    // Cap work even for cyclic or unusually dense connector graphs.
    size_t remaining = 512;
    while (!pending.empty())
    {
        if (remaining-- == 0) return entries;
        const auto* lane = pending.front();
        pending.pop_front();
        const auto plan = plans.at(lane);
        for (const auto* prev : lane->previousLanes())
        {
            if (prev->parent() != section && prev->parent() != via) continue;
            const auto it = plans.find(prev);
            if (it != plans.end() && it->second.changes <= plan.changes) continue;
            plans[prev] = plan;
            // An internal connector is crossed without a lateral move.
            plans[prev].latest = prev->length();
            pending.push_front(prev);
        }
        if (lane->parent() != section) continue;
        const auto* segment = dynamic_cast<const LaneInSection*>(lane);
        if (!segment) continue;
        for (const auto side : {LP::Left, LP::Right})
        {
            for (const auto& neighbor : segment->sideLanes(side))
            {
                const auto* source = neighbor.second;
                const auto it = plans.find(source);
                if (it != plans.end() && it->second.changes <= plan.changes) continue;
                // Count only the actual overlap. A turn pocket may start
                // partway along a longer lane, with its own distance origin.
                const double begin = neighbor.first.lower();
                const double end = min(neighbor.first.upper(), plan.latest);
                const double offset = max(0.0, source->lineSegment()
                    ->calcFootOfPerpendicularLength(lane->lineSegment()->pointBegin()));
                const double room = min(end - begin, source->length() - offset);
                const double usable = min({room, clearLength(lane, creep) - begin,
                                           clearLength(source, creep) - offset});
                Preparation candidate = plan;
                ++candidate.changes;
                candidate.latest = offset + usable - move;
                candidate.slack = min(plan.slack, usable - move);
                candidate.queued = plan.queued || usable < room;
                if (it != plans.end() && it->second.changes == candidate.changes
                    && it->second.slack >= candidate.slack) continue;
                plans[source] = candidate;
                pending.push_back(source);
            }
        }
    }

    vector<const Lane*> accepted;
    vector<const Lane*> direct;
    Preparation worst;
    bool disconnected = false;
    for (const auto* entry : entries)
    {
        const auto it = plans.find(entry);
        if (it == plans.end())
        {
            disconnected = true;
            continue;
        }
        const auto& plan = it->second;
        if (!plan.changes || (move > 0 && plan.slack >= 0))
        {
            accepted.push_back(entry);
            if (depth == 1 && !plan.changes) direct.push_back(entry);
        }
        if (plan.slack < worst.slack
            || (plan.slack == worst.slack && plan.changes > worst.changes))
        {
            worst = plan;
        }
    }
    if (gv.getFlag("FLAG_TRACE_LANE_LOOKAHEAD"))
    {
        const char* reason = disconnected || (worst.changes && !(move > 0))
            ? "unavailable" : !worst.changes ? "aligned"
            : worst.slack >= 0 ? "enough" : worst.queued ? "queue" : "short";
        const double required = worst.changes * move;
        ostringstream out;
        out << "lane_lookahead vehicle=" << vehicle.id()
            << " section=" << section->id() << " depth=" << depth
            << " changes=" << worst.changes << " speed_mps=" << speed
            << " required_m=" << required << " available_m="
            << (worst.changes ? max(0.0, required + worst.slack) : 0)
            << " reason=" << reason << '\n';
#pragma omp critical(out_critical)
        cout << out.str();
    }
    // 次の単路の入口に限る。遠方の候補を削って上流の準備を強制しない。
    // Break ties only at the next entry. Preserve all feasible choices farther ahead.
    if (!direct.empty() && direct.size() < accepted.size()
        && canEnterDirectly(vehicle, direct))
    {
        return direct;
    }
    // 全候補が不足したときは直近の合法な交差点通過を優先する。
    // If no entry suffices, preserve the immediate legal movement.
    return accepted.empty() ? entries : accepted;
}

// 現車線から横移動なしで到達できる流出車線を探す。乱数は消費しない。
// Follow actual connectors, without shifting or drawing random numbers.
template<class Accept>
bool findExit(const Lane* lane, const Section* section, const Intersection* via,
              const Accept& accept, vector<const Lane*>& path, size_t& remaining)
{
    if (!remaining || find(path.begin(), path.end(), lane) != path.end()) return false;
    --remaining;
    path.push_back(lane);
    for (const auto* next : lane->nextLanes())
    {
        if (lane->parent() == via && next->parent() != via)
        {
            const auto* out = dynamic_cast<const Section*>(next->parent());
            if (out && accept(out))
            {
                path.push_back(next);
                return true;
            }
        }
        else if ((next->parent() == section || next->parent() == via)
                 && findExit(next, section, via, accept, path, remaining))
        {
            return true;
        }
    }
    path.pop_back();
    return false;
}

bool unsafeExit(const Vehicle& vehicle, const Intersection* from,
                const Intersection* via, const Section* road)
{
    const auto* next = road->anotherIntersection(via);
    return vehicle.isUnintendedTerminal(next) || !via->hasValidPath(from, next)
        || road->entryRestriction(from, via, *vehicle.body()->type());
}

// 分岐先に横移動が必要な入口と不要な入口の両方があるときだけ絞り込む。
// Narrow the choice only if the current lane feeds both a direct entry
// and an entry requiring a downstream lane change.
vector<const Lane*> directTurnEntries(
    const Vehicle& vehicle, const Section* approach, const Intersection* front,
    const Section* entrySection, const Intersection* via)
{
    const auto* from = approach->anotherIntersection(front);
    const auto* route = vehicle.globalRoute();
    if (vehicle.endsRoadLegAt(via) || route->next(from, front) != via)
        return {};
    const auto* turn = route->next(front, via);
    const auto* outgoing = turn ? via->nextSection(turn) : nullptr;
    if (!outgoing || outgoing == entrySection || outgoing == approach || turn == from)
        return {};
    const auto* station = dynamic_cast<const CSNodeFast*>(via);
    if ((station && !station->allowsPassage())
        || unsafeExit(vehicle, from, front, entrySection)
        || unsafeExit(vehicle, front, via, outgoing))
        return {};

    const auto* current = vehicle.location()->lane();
    const auto turnLanes = outgoing->lanesFrom(via);
    vector<const Lane*> direct;
    bool indirect = false;
    for (const auto* lane : entrySection->lanesFrom(front))
    {
        if (feeds(lane, entrySection, via, turnLanes)) direct.push_back(lane);
        else if (feeds(current, approach, front, {lane})) indirect = true;
    }
    if (indirect && !direct.empty() && canEnterDirectly(vehicle, direct))
        return direct;
    return {};
}

} // namespace

//==============================================================================
bool LocalLaneRouter::hasDepartureExit(
    const Vehicle& vehicle, const Section* section, const Lane* lane)
{
    // 単路内の分岐点を越えて実際の交差点を使う。
    // A departure lane can end at an internal fork before this junction.
    const auto* via = section->intersection(section->isUp(lane));
    if (vehicle.endsRoadLegAt(via)) return true;
    const auto* from = section->anotherIntersection(via);
    const auto legal = [&](const Section* candidate) {
        return !unsafeExit(vehicle, from, via, candidate);
    };
    vector<const Lane*> path;
    size_t budget = 512;
    return findExit(lane, section, via, legal, path, budget);
}

//==============================================================================
void LocalLaneRouter::setVehicle(
    Vehicle* vehicle, VehicleGlobalRoute* globalRoute,
    VehicleLocalRoute* localRoute)
{
    _vehicle     = vehicle;
    _globalRoute = globalRoute;
    _localRoute  = localRoute;
}

//==============================================================================
void LocalLaneRouter::localReroute(
    const Section* section, const Lane* lane, const double distance)
{
    assert(section->containsLane(lane));

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 進行方向の交差点と転回方向
    // Intersections ahead and direction of turning
    const Intersection* frontIntersection = nullptr;
    const Intersection* nextIntersection  = nullptr;
    int                 frontDirection    = -1;
    _getFrontIntersectionAndTurning(
        section, lane, &frontIntersection, &nextIntersection, &frontDirection);
    if (_vehicle->routingFailed())
    {
        return;
    }

    // 経由する単路
    // Section(s) to pass
    vector<const Section*> ways;
    ways.push_back(section);

    // ゴールとなるレーン
    // Goal lanes
    vector<const Lane*> goalLanes;
    _decideGoalLanes(section, frontIntersection, frontDirection, goalLanes);

    if (goalLanes.empty())
    {
        ostringstream sse;
        sse << "Vehicle[" << _vehicle->id() << "] in Lane[" << lane->id()
            << "(@" << section->id() << ") could not decide goal lanes."
            << endl;
        sse << "\tfrontIntersection: " << frontIntersection->id();
        if (nextIntersection)
        {
            sse << ", nextIntersection: " << nextIntersection->id();
        }
        sse << endl << "\tways: ";
        for (auto itr : ways)
        {
            sse << itr->id() << " ";
        }
        sse << endl;
        amu::msg::error(sse.str());
        exit(EXIT_FAILURE);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 周囲のレーンの探索
    // Search peripheral lanes
    const bool hasFoundValidLocalRoute = _searchPeripheralLanes(
        lane, distance, frontIntersection, nextIntersection, ways, goalLanes);
#ifdef INCLUDE_TRAMS
    // 路面電車の場合は以下の処理は必要ない
    // In the case of trams, the following processing is not needed.
    if (typeid(*_vehicle) == typeid(VehicleTram))
    {
        return;
    }
#endif //INCLUDE_TRAMS

    /*
     * 経路が見つからなかった場合，ひとまず目前の交差点を目的の方向に通過する
     * ことだけをめざす
     *
     * If a valid local route still cannot be found, just aim to pass the
     * intersection in front of the vehicle in the desired direction.
     */
    if (!hasFoundValidLocalRoute)
    {
        const Section* nextSection = nullptr;
        if (nextIntersection)
        {
            nextSection = frontIntersection->nextSection(nextIntersection);
        }
        if (nextSection)
        {
            vector<const Section*> shortWays;
            shortWays.push_back(section);
            shortWays.push_back(nextSection);
            vector<const Lane*> exitLanes
                = nextSection->lanesFrom(frontIntersection);
            if (!exitLanes.empty())
            {
                _searchPeripheralLanes(
                    lane, distance, frontIntersection, nextIntersection,
                    shortWays, exitLanes);
                // 直近の交差点を通過できても元の目標には届かない。
                // This shorter search can only supply fallback paths.
                for (auto& match : _routeMatch)
                {
                    if (match == RouteMatch::Reached)
                    {
                        match = RouteMatch::Fallback;
                    }
                }
            }
        }
    }

    /*
     * 対象レーンの効用を計算し車線変更先を決定する
     *
     * Calculate the utilities of the candidate lanes and decide target lane to
     * change to
     */
    // 横移動中も交差点内の経路は更新するが、横移動の向きは完了まで保つ。
    // Refresh the path through the junction without changing an active shift.
    if (!_vehicle->decision()->isLaneChangeActive())
    {
        decideTargetLane(section, lane, distance);
    }
    if (nextIntersection)
    {
        _prepareMandatoryTurn(section, frontIntersection, nextIntersection);
    }
}

//==============================================================================
void LocalLaneRouter::_prepareMandatoryTurn(
    const Section* approach, const Intersection* via, const Intersection* next)
{
    const auto* entry = _localRoute->lastLane();
    const auto* road = via->nextSection(next);
    if (!entry || !road) return;
    if (entry->parent() != road)
    {
        // 現車線の流出先が予定と異なる。行止まりより合法な回復路を優先する。
        // A missed turn may have a legal recovery on the current lane.
        const auto& connectors = _localRoute->lanesInIntersection();
        if (connectors.empty()) return;
        // 横移動できなくなっても、現車線から安全に迂回できる場合がある。
        // A periodic replan can lose the lateral target near the line.
        // Keep checking for a legal exit from the current lane.
        const bool pending = _localRoute->requiresLaneChange();
        const auto* from = approach->anotherIntersection(via);
        const auto* out = via->nextSection(connectors.back());
        if (!out || out == road) return;
        const bool unsafe = unsafeExit(*_vehicle, from, via, out);
        if (!pending && !unsafe) return;
        if (unsafe)
        {
            vector<const Lane*> path;
            size_t budget = 512;
            const auto legal = [&](const Section* candidate) {
                return !unsafeExit(*_vehicle, from, via, candidate);
            };
            if (findExit(_localRoute->firstLane(), approach, via, legal, path, budget))
            {
                _localRoute->clearLanesInIntersection();
                _localRoute->setMainLaneInIntersection(nullptr);
                _localRoute->setTurning(RD::NONE);
                _localRoute->setLocalRoute(path);
                _setIntersectionLanes(path, via);
                _routeMatch[LP::Center] = RouteMatch::Fallback;
                out = via->nextSection(_localRoute->lanesInIntersection().back());
            }
            // 車線変更候補を失っても、行止まりへの進入禁止は維持する。
            // A lost lateral target must not bypass the terminal guard.
        }
        if (out && out != road) _missedTurn = out->anotherIntersection(via);
        return;
    }

    // 最終的に選んだ入口だけを評価する。長い単路や正当な直進は変更しない。
    // Only the selected entry matters. Do no connector search on long sections.
    if (_vehicle->endsRoadLegAt(next)) return;
    const auto* segment = dynamic_cast<const LaneInSection*>(entry);
    if (!segment || (segment->sideLanes(LP::Left).empty()
                     && segment->sideLanes(LP::Right).empty())) return;
    const auto& gv = AppMates::getGVManager();
    const double dt = AppMates::getTimeManager().unit();
    const LaneShiftWindow window(road->laneWidth(), gv.getNumeric("ERROR_VELOCITY") / 3600.,
                                 dt, _vehicle->body()->maxAcceleration());
    const double speed = max({_vehicle->velocity(), entry->speedLimit() / 3600.,
                              _localRoute->firstLane()->speedLimit() / 3600.});
    const int moves = road->numIn(road->intersection(0) == via ? 0 : 1) - 1;
    if (moves <= 0 || window.steps <= 0
        || window.entrySpeed(entry->length(), moves) >= speed) return;
    const auto* after = _globalRoute->next(via, next);
    const auto* wanted = after ? next->nextSection(after) : nullptr;
    if (!wanted || unsafeExit(*_vehicle, via, next, wanted)) return;
    const auto* fallback = entry;
    for (size_t n = 0; fallback && n < 512; ++n)
    {
        if (fallback->parent() == next && next->nextSection(fallback)) break;
        fallback = fallback->nextStraightLane();
    }
    if (!fallback || fallback->parent() != next) return;
    const auto* straight = next->nextSection(fallback);
    if (!straight || straight == wanted) return;
    const bool unsafe = unsafeExit(*_vehicle, via, next, straight);
    const auto reaches = [&](const Lane* lane) {
        vector<const Lane*> path;
        size_t budget = 512;
        return findExit(lane, road, next,
                        [wanted](const Section* out) { return out == wanted; },
                        path, budget);
    };
    if (reaches(entry)) return;
    for (const auto side : {LP::Left, LP::Right})
    {
        // 連続変更では中間車線の完了ステップも縦に進む。
        // Reserve room for all consecutive moves across the entry lanes.
        const Lane* lane = entry;
        double offset = 1.e-7;
        double room = entry->length();
        for (int count = 1; count <= moves; ++count)
        {
            const Lane* target = nullptr;
            double position = 0;
            lane->getSideLaneDistance(offset, side, &target, &position);
            if (!target || target == lane || target->parent() != road) break;
            room = min(room, target->length() - position);
            if (reaches(target))
            {
                // 合法な迂回先があっても、隣接車線だけが予定方向へ通じる
                // 短い単路では進入前に準備する。途中の分岐を単路末と扱わない。
                // A legal detour does not remove the need to prepare for a turn.
                // For one shift, only use the overlap available from the entry.
                // A split within the section is not the end of the approach.
                if (!unsafe && count == 1)
                {
                    if (road->containsNextLane(entry) || road->containsNextLane(target))
                        return;
                    double end = 0;
                    for (const auto& range : segment->sideLanes(side))
                    {
                        if (range.second == target && range.first.lower() <= offset
                            && offset < range.first.upper())
                            end = max(end, range.first.upper());
                    }
                    room = min(room, end);
                    if (room < _vehicle->body()->bodyLength()) return;
                }
                const double limit = window.entrySpeed(room, count);
                if (limit > 0 && limit < speed) _entrySpeed = limit;
                return;
            }
            lane = target;
            offset = position;
        }
    }
}

//==============================================================================
void LocalLaneRouter::decideTargetLane(
    const Section* section, const Lane* lane, const double distance)
{
    // それぞれの車線 (Left, Center, Right) の効用を求める
    // calculate utility for each lane (Left, Center, Right)
    _calcUtilities(section, lane, distance);

    // 効用の最大値とその車線を求める
    // Find the maximum utility and it lane
    int    maxDirection = LP::Center;
    double maxUtility   = 0.0;

    for (unsigned int i = 0; i < 3; i++)
    {
        if (i == LP::Center || !_targetLanes[i])
        {
            continue;
        }
        if (_utilities[i] > maxUtility)
        {
            maxDirection = i;
            maxUtility   = _utilities[i];
        }
    }

    _localRoute->setTargetDirection(static_cast<LP::Type>(maxDirection));

    _localRoute->setTargetLane(_targetLanes[maxDirection]);
    _localRoute->setTargetUtility(min(maxUtility, 1.0));
}

//==============================================================================
void LocalLaneRouter::_getFrontIntersectionAndTurning(
    const Section* section, const Lane* lane,
    const Intersection** result_frontIntersection,
    const Intersection** result_nextIntersection, int* result_frontDirection)
{
    // 背後の交差点
    // Intersection behind
    const Intersection* rearIntersection
        = section->intersection(!section->isUp(lane));
    assert(rearIntersection);

    // 目前の交差点
    // Intersection in front
    *result_frontIntersection = section->intersection(section->isUp(lane));
    assert(result_frontIntersection);

    // 目前の交差点の次に目指す交差点
    // The intersection aimed for after the intersection in front
    *result_nextIntersection = nullptr;

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 終点・充電先では、その先の交差点を検索しない。
    // A destination or a charging stop needs no exit on approach.
    if (_vehicle->endsRoadLegAt(*result_frontIntersection))
    {
        *result_frontDirection = 0;
        return;
    }

    // 通過禁止の構内を、経路を外れたときの規制緩和でも通り抜けない。
    // Even a relaxed fallback after a route deviation cannot cross a closed site.
    const auto* station = dynamic_cast<const CSNodeFast*>(*result_frontIntersection);
    if (station && !station->allowsPassage())
    {
        _vehicle->stopRouting(rearIntersection, station, nullptr, "cs_passage");
        return;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 大域的経路に沿った正当なnextIntersection
    // Proper next intersection along the global route
    *result_nextIntersection
        = _globalRoute->next(rearIntersection, *result_frontIntersection);
    // 交差点内の進路を決める前に、行止まりへの誤った経路を修復する。
    // Repair a stale path before committing a connector. Keep the goal and
    // outstanding waypoints even when recovery fails.
    if (_vehicle->isUnintendedTerminal(*result_nextIntersection))
    {
        *result_nextIntersection = nullptr;
        if (_vehicle->reroute(rearIntersection, *result_frontIntersection, false))
        {
            *result_nextIntersection
                = _globalRoute->next(rearIntersection, *result_frontIntersection);
        }
        else if (_vehicle->routingFailed())
        {
            return;
        }
    }
    if (_vehicle->strictRouting() && *result_nextIntersection)
    {
        const auto* outgoing
            = (*result_frontIntersection)->nextSection(*result_nextIntersection);
        if (!outgoing || !(*result_frontIntersection)->hasValidPath(
                rearIntersection, *result_nextIntersection)
            || outgoing->entryRestriction(
                rearIntersection, *result_frontIntersection, *_vehicle->body()->type()))
        {
            *result_nextIntersection = nullptr;
        }
    }

    /*
     * 事前の大域的経路探索に失敗しているとnextIntersectionを決められない．
     * 規制を守りながら到達可能な交差点をnextIntersectionとしてひとまず登録する．
     *
     * In the case the previous route search has failed, nextIntersection
     * cannot be determined. The intersection that can be reached while keeping
     * regulations is temporarily registered as nextIntersection.
     */
    if (!(*result_nextIntersection))
    {
        *result_nextIntersection = _getAlternativeNextInter(
            rearIntersection, *result_frontIntersection, true);
    }

    // それでもnextIntersectionが決まらない場合は規制を無視する
    // If the next intersection is still not determined, ignore regulations
    const bool relaxed = !(*result_nextIntersection);
    if (relaxed && _vehicle->strictRouting())
    {
        _vehicle->stopRouting(rearIntersection, *result_frontIntersection,
                              nullptr, "no_legal_candidate");
        return;
    }
    if (relaxed)
    {
        ostringstream ssw;
        ssw << "Vehicle[" << _vehicle->id() << "] violates traffic regulation"
            << " around intersection[" << (*result_frontIntersection)->id()
            << "]" << endl;
        amu::msg::warn(ssw.str());
        *result_nextIntersection = _getAlternativeNextInter(
            rearIntersection, *result_frontIntersection, false);
    }

    if (auto* observation = _vehicle->routeObservation())
    {
        observation->localChoice(
            rearIntersection, *result_frontIntersection,
            *result_nextIntersection, relaxed);
    }

    *result_frontDirection
        = (*result_frontIntersection)->direction(*result_nextIntersection);
}

//==============================================================================
const Intersection* LocalLaneRouter::_getAlternativeNextInter(
    const Intersection* rearIntersection, const Intersection* frontIntersection,
    bool keepsRegulation) const
{
    vector<const Intersection*> candidates;

    /*
     * 直進，左折，右折，その他の転回の順で優先される
     *
     * Priority is given in the following order: going straight, turning left,
     * turning right, others.
     */
    if (frontIntersection->nextStraight(rearIntersection))
    {
        candidates.emplace_back(
            frontIntersection->nextStraight(rearIntersection));
    }
    if (frontIntersection->nextLeft(rearIntersection))
    {
        candidates.emplace_back(frontIntersection->nextLeft(rearIntersection));
    }
    if (frontIntersection->nextRight(rearIntersection))
    {
        candidates.emplace_back(frontIntersection->nextRight(rearIntersection));
    }
    if (frontIntersection->nextAnother(rearIntersection))
    {
        candidates.emplace_back(
            frontIntersection->nextAnother(rearIntersection));
    }
    // 優先方向以外にも通行できる流出先があるかを調べる．
    // In strict mode also consider exits beyond the preferred directions.
    if (_vehicle->strictRouting())
    {
        for (int i = 0; i < frontIntersection->numNexts(); ++i)
        {
            candidates.push_back(frontIntersection->next(i));
        }
    }
    for (auto itr : candidates)
    {
        const Section* nextSection = frontIntersection->nextSection(itr);
        if (_vehicle->strictRouting()
            && !frontIntersection->hasValidPath(rearIntersection, itr))
        {
            continue;
        }
        if (!keepsRegulation || !nextSection->entryRestriction(
                rearIntersection, frontIntersection, *_vehicle->body()->type()))
        {
            return itr;
        }
    }

    return nullptr;
}

//==============================================================================
bool LocalLaneRouter::_decideGoalLanes(
    const Section* section, const Intersection* frontIntersection,
    int frontDirection, vector<const Lane*>& result_goalLanes)
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 終点・充電先への実際の進入方向を使う。
    // Use the actual approach to the destination or charging stop.
    if (_vehicle->endsRoadLegAt(frontIntersection))
    {
        vector<const Lane*> lanes = frontIntersection->lanesFrom(section);
        result_goalLanes.swap(lanes);
        return !(result_goalLanes.empty());
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 車線変更が可能な単路部に流入するための farGoalLanes の決定
     *
     * Determine farGoalLanes for flowing into a section where lane change is
     * executable
     */
    const Intersection* prevIntersection = frontIntersection;
    ASSERT_MSG(frontDirection != -1);

    // prevIntersectionからnextIntersectionへの単路部
    // Section from prevIntersection to nextIntersection
    const Section* nextSection = frontIntersection->nextSection(frontDirection);

    // nextSectionの次に通過することになる単路部
    // Section to be passed after nextIntersection
    const Intersection* nextIntersection
        = nextSection->anotherIntersection(prevIntersection);

    // farGoalLanesまでに通過すべき単路部の列
    // Section sequence to be passed to farGoalLanes
    vector<const Section*> farWays;
    farWays.push_back(nextSection);

    if (AppMates::getGVManager().getFlag("FLAG_DYNAMIC_LANE_LOOKAHEAD")
#ifdef INCLUDE_TRAMS
        && !dynamic_cast<const VehicleTram*>(_vehicle)
#endif
    )
    {
        // 進入する車線を選べる単路だけが、さらに上流の車線選択に影響する。
        // Propagate constraints through at most eight downstream sections.
        // A single entry leaves no upstream lane choice to optimize.
        vector<vector<const Lane*>> entries{nextSection->lanesFrom(prevIntersection)};
        vector<const Intersection*> junctions;
        while (farWays.size() <= 8 && entries.back().size() > 1
               && !_vehicle->endsRoadLegAt(nextIntersection))
        {
            const auto* after = _globalRoute->next(prevIntersection, nextIntersection);
            if (!after) break;
            const auto* next = nextIntersection->nextSection(after);
            const auto* station = dynamic_cast<const CSNodeFast*>(nextIntersection);
            if (!next || next == section || (station && !station->allowsPassage())
                || find(farWays.begin(), farWays.end(), next) != farWays.end()
                || next->entryRestriction(
                    prevIntersection, nextIntersection, *_vehicle->body()->type()))
                break;
            auto exits = next->lanesFrom(nextIntersection);
            if (exits.empty()) break;
            junctions.push_back(nextIntersection);
            entries.emplace_back(std::move(exits));
            farWays.push_back(next);
            prevIntersection = nextIntersection;
            nextIntersection = after;
        }
        result_goalLanes = std::move(entries.back());
        for (size_t depth = junctions.size(); depth > 0; --depth)
        {
            const size_t i = depth - 1;
            result_goalLanes = preparedEntries(
                *_vehicle, farWays[i], junctions[i], entries[i], result_goalLanes, depth);
        }
        return !result_goalLanes.empty();
    }

    if (nextSection->numIn(nextSection->intersection(0) == prevIntersection ? 0 : 1) > 1
        && _vehicle->location()->lane()->nextLanes().size() > 1
        && AppMates::getGVManager().getFlag("FLAG_PREFER_DIRECT_TURN_LANES")
#ifdef INCLUDE_TRAMS
        && !dynamic_cast<const VehicleTram*>(_vehicle)
#endif
    )
    {
        auto lanes = directTurnEntries(
            *_vehicle, section, frontIntersection, nextSection, nextIntersection);
        if (!lanes.empty())
        {
            result_goalLanes.swap(lanes);
            return true;
        }
    }

    // 車線変更可能な単路部に到達するまで探索する
    // Search until reaching section where lane-change is executable
    while (true)
    {
        if (nextSection->canAcceptLaneShift(prevIntersection))
        {
            break;
        }
        else if ((nextSection->lanesFrom(prevIntersection)).size() == 1)
        {
            // 1車線しかないので車線変更は必要ない
            // Only one lane, so no lane-change needed
            break;
        }
        else if (_vehicle->endsRoadLegAt(nextIntersection))
        {
            // 次の単路部はないので探索できない
            // Cannot search because there is no next section
            break;
        }

        // 次の単路部に探索を進める
        // Advance the search to the next section
        const Intersection* oldIntersection = prevIntersection;
        prevIntersection                    = nextIntersection;
        nextIntersection
            = _globalRoute->next(oldIntersection, prevIntersection);
        if (!nextIntersection)
        {
            // 大域経路探索に失敗していた場合
            // In the case the global routing has failed
            prevIntersection = oldIntersection;
            break;
        }

        nextSection = prevIntersection->nextSection(nextIntersection);
        farWays.push_back(nextSection);
    }

    vector<const Lane*> farGoalLanes = nextSection->lanesFrom(prevIntersection);

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // farGoalLanes から逆順に辿り goalLanes を決定する
    // Determine goalLanes by tracing backwards from farGoalLanes
    _bfReverseSearchLocalRoute(
        farGoalLanes, farWays, frontIntersection, result_goalLanes);

    return !(result_goalLanes.empty());
}

//==============================================================================
bool LocalLaneRouter::_searchPeripheralLanes(
    const Lane* lane, double distance, const Intersection* frontIntersection,
    const Intersection* nextIntersection, vector<const Section*>& ways,
    vector<const Lane*>& goalLanes)
{
    clear();
    vector<const Lane*> lanes;

    // 中央レーンの探索
    // Search the current lane.
    _targetLanes[LP::Center] = lane;
    _routeMatch[LP::Center]  = _getLocalLaneRoute(
        lane, frontIntersection, nextIntersection, ways, goalLanes, lanes);

    // 中央レーンの探索が失敗した場合は代替経路を設定
    // Set alternate route if fail to search the center lane
    if (lanes.empty())
    {
        _getAltLocalRoute(lane, frontIntersection, ways, lanes);
    }

    // 中央レーンの探索結果のみ記録
    // Record only the search result of the center lane
    _localRoute->clearLocalRoute();
    _localRoute->clearLanesInIntersection();
    _localRoute->setMainLaneInIntersection(nullptr);
    _localRoute->setTurning(RD::NONE);
    _localRoute->setLocalRoute(lanes);
    _setIntersectionLanes(lanes, frontIntersection);

    // 同じ回数の車線変更で届く左右の候補を比較する。代替しかなければ
    // さらに外側を調べるが、実際に変更する先は常に直隣に限る。
    // Search both sides at each depth. Keep looking past fallbacks but
    // only offer the immediate neighbor for the next lane change.
    LaneRoutePreference preference(_routeMatch[LP::Center]);
    const Lane* outer[3] = {lane, lane, lane};
    const int   laneCount = static_cast<int>(lane->parent()->lanes().size());
    for (int depth = 1; depth < laneCount; ++depth)
    {
        for (const auto dir : {LP::Left, LP::Right})
        {
            if (!outer[dir])
            {
                continue;
            }
            outer[dir] = outer[dir]->sideLane(dir, distance);
            if (!outer[dir])
            {
                continue;
            }
            const auto match = _getLocalLaneRoute(
                outer[dir], frontIntersection, nextIntersection, ways,
                goalLanes, lanes);
            if (depth == 1)
            {
                _targetLanes[dir] = outer[dir];
                _routeMatch[dir]  = match;
            }
            if (preference.consider(dir, depth, match))
            {
                _desiredLocalRoute = lanes;
            }
        }
        if (preference.reached() || (!outer[LP::Left] && !outer[LP::Right]))
        {
            break;
        }
    }

    return preference.countChanges(_routeMatch, _numLaneChangeRequired);
}

//==============================================================================
void LocalLaneRouter::_calcUtilities(
    const Section* section, const Lane* lane, double distance)
{
    // インセンティブの計算
    // Calculate incentives
    _calcRouteIncentives(section, lane, distance);
    // _calcSpeedIncentives(section, lane, distance);

    // 効用の更新
    // Update utility
    for (unsigned int i = 0; i < 3; i++)
    {
        if (!_targetLanes[i] || i == LP::Center)
        {
            _utilities[i] = 0.0;
            continue;
        }
        _utilities[i] = _routeIncentives[i]; // + _speedIncentives[i];
    }
}

//==============================================================================
void LocalLaneRouter::_calcRouteIncentives(
    const Section* section, const Lane* lane, double distance)
{
    double distanceToNext = section->distanceToNext(lane, distance);

    //------------------------------------------------------------------
    // レーンから離脱する願望
    // Desire to leave lane
    double dr[3];
    for (unsigned int i = 0; i < 3; i++)
    {
        if (_numLaneChangeRequired[i] == 0)
        {
            dr[i] = 0;
        }
        else if (!_targetLanes[i])
        {
            dr[i] = 1;
        }
        else
        {
            dr[i] = AppMates::getGVManager().laneChange().urgency(
                distanceToNext, _vehicle->velocity() * 1000., _numLaneChangeRequired[i]);
        }
    }

    //------------------------------------------------------------------
    // それぞれのレーンの経路インセンティブを求める
    // Calculate route incentive for each lane
    for (unsigned int i = 0; i < 3; i++)
    {
        if (i == LP::Center)
        {
            _routeIncentives[i] = 0;
            continue;
        }
        if (_numLaneChangeRequired[i] < _numLaneChangeRequired[LP::Center])
        /* _numLaneChangeRequired[i] == 0 in the paper */
        {
            if (dr[LP::Center] > dr[i])
            {
                _routeIncentives[i] = dr[LP::Center];
            }
            else if (fabs(dr[i] - dr[1]) < 1.0e-6)
            {
                _routeIncentives[i] = 0;
            }
            else
            {
                _routeIncentives[i] = -dr[i];
            }
        }
        else
        {
            _routeIncentives[i] = -dr[i]; // -DBL_MAX in the paper
        }
    }
}

//==============================================================================
void LocalLaneRouter::_calcSpeedIncentives(
    const Section* section, const Lane* lane, double distance)
{
    double vAnt[3];

    for (unsigned int i = 0; i < 3; i++)
    {
        vAnt[i]             = 0;
        _speedIncentives[i] = 0.0;

        if (!_targetLanes[i])
        {
            continue;
        }

        // 先行車を取得する
        // Get the preceding vehicle
        const ObjectInLane* agent;
        double              gap;
        _targetLanes[i]->getFrontAgentFar(
            distance + 1.0e-3, AppMates::getGVManager().laneChange().distanceM, &agent, &gap);
        const Vehicle* front
            = dynamic_cast<Vehicle*>(const_cast<ObjectInLane*>(agent));

        if (front && front->behavior()->isNotifying())
        {
            // 先行車両が車線変更中は速度インセンティブを求めない
            // Not calculate speed incentives
            for (unsigned int j = 0; j < 3; j++)
            {
                _speedIncentives[j] = 0.0;
            }
            return;
        }

        double distanceToNext = section->distanceToNext(lane, distance);
        if (distanceToNext < _vehicle->body()->bodyLength() * 5
            && _routeIncentives[i] < 0)
        {
            /*
             * 交差点に近ければ大域的経路を外れる車線変更は行わない
             *
             * Not change lanes that deviate from the global route if the
             * vehicle is close to the next intersection
             */
            _speedIncentives[i] = 0.0;
            continue;
        }

        // 希望速度
        // Desired speed
        double vDes = _targetLanes[i]->speedLimit() / 3.6; // [km/h]->[m/sec]

        // 予想速度を求める
        // Calculate anticipation speed
        if (!front)
        {
            vAnt[i] = vDes;
        }
        else
        {
            vAnt[i] = ((1 - gap / AppMates::getGVManager().laneChange().distanceM) * front->velocity()
                       * 1000) // [m/msec]->[m/sec]
                + (gap / AppMates::getGVManager().laneChange().distanceM * vDes);
        }
    }

    for (unsigned int i = 0; i < 3; i++)
    {
        if (i == LP::Center)
        {
            _speedIncentives[i] = 0;
        }
        else
        {
            _speedIncentives[i]
                = (vAnt[i] - vAnt[LP::Center] - 1) / VELOCITY_GAIN;
        }
    }
}

//==============================================================================
LocalLaneRouter::RouteMatch LocalLaneRouter::_getLocalLaneRoute(
    const Lane* startLane, const Intersection* frontIntersection,
    const Intersection* nextIntersection, vector<const Section*>& ways,
    vector<const Lane*>& goalLanes, vector<const Lane*>& result_lanes)
{
    result_lanes.clear();
    const Section* nextSection = nullptr;
    if (nextIntersection)
    {
        nextSection = frontIntersection->nextSection(nextIntersection);
    }
    bool isNextSectionIncluded = false;

    const bool reached = _dfSearchLocalRoute(
        startLane, ways, nextSection, goalLanes, result_lanes,
        isNextSectionIncluded);
    if (result_lanes.empty())
    {
        return RouteMatch::NoPath;
    }
    assert(result_lanes.front() == startLane);
    return reached ? RouteMatch::Reached : RouteMatch::Fallback;
}

//==============================================================================
bool LocalLaneRouter::_getAltLocalRoute(
    const Lane* lane, const Intersection*, std::vector<const Section*>& ways,
    std::vector<const Lane*>& result_lanes)
{
    result_lanes.clear();
    result_lanes.push_back(lane);

    // nextStraightLane を次々に追加する
    // Add nextStraightLane one after another
    const Lane* nextLane = lane;
    while (true)
    {
        nextLane = nextLane->nextStraightLane();
        if (!nextLane)
        {
            // TramLane の場合に nextLane が NULL となりうる
            // nextLane can be NULL for TramLane
            break;
        }
        result_lanes.push_back(nextLane);

        // nextLane が ways から外れたら終了
        // Exit when nextLane is out of ways
        auto& parent = *(nextLane->parent());
        if ((typeid(parent) == typeid(Section)
             && find(ways.begin(), ways.end(), nextLane->parent())
                 == ways.end())
            || _vehicle->endsRoadLegAt(&parent))
        {
            break;
        }
    }

    return true;
}

//==============================================================================
bool LocalLaneRouter::_dfSearchLocalRoute(
    const Lane* startLane, vector<const Section*>& ways,
    const Section* nextSection, vector<const Lane*>& goalLanes,
    vector<const Lane*>& result_lanes, bool& result_isNextSectionIncluded)
{
    // 探索状況を保持するスタック
    // Stack that holds the search status
    vector<const Lane*> searchStack;
    searchStack.clear();
    searchStack.emplace_back(startLane);

    // 探索済みの要素
    // Already visited element
    vector<const Lane*> visited;
    visited.clear();

    /*
     * レーンとその上流のレーンのペア <下流, 上流> を格納するテーブル．合流を
     * 扱う必要．
     *
     * Table that stores pairs of lanes and their upstream lanes <downstream,
     * upstream>. Necessary to deal with confluence.
     */
    unordered_map<const Lane*, const Lane*> lanePairs;
    lanePairs.clear();

    // goalLanes の代替候補
    // Alternative candidates of goalLanes
    const Lane* altGoalLane     = nullptr;
    double      altGoalDistance = DBL_MAX;

    while (true)
    {
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索終了
        // End of search
        if (searchStack.empty())
        {
            break;
        }

        //+++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索の先頭が成功条件を満たすか判定
        // Judge whether the head satisfies the condition of success
        const Lane* headLane = searchStack.back();

        if (!result_isNextSectionIncluded && headLane->parent() == nextSection)
        {
            result_isNextSectionIncluded = true;
        }
        if (find(goalLanes.begin(), goalLanes.end(), headLane)
            != goalLanes.end())
        {
            /*
             * 探索成功．探索結果を逆順に辿り，最後に反転する．
             *
             * Search succeeded. Traverse the search results in reverse order,
             * and then reverse at the end.
             */
            const Lane* downstream = headLane;
            while (true)
            {
                result_lanes.push_back(downstream);
                if (downstream == startLane)
                {
                    break;
                }
                else
                {
                    downstream = lanePairs[downstream];
                    continue;
                }
            }
            reverse(result_lanes.begin(), result_lanes.end());

            return true;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        /*
         * 探索の先頭が失敗条件を満たすか判定
         *   正しい単路部の次の交差点はかならず正しいため，先頭が単路部にある
         *   場合のみ判定する
         *
         * Judge whether the head satisfies the condition of failure
         *   Since the intersection next to the correct section is always
         *   correct, judge only when the head at a section.
         */
        if (typeid(*(headLane->parent())) == typeid(Section)
            && find(ways.begin(), ways.end(), headLane->parent()) == ways.end())
        {
            // 代替ゴールとなりうる車線の保存
            // Save lane that can be an alternate goal
            if (headLane->parent() == goalLanes[0]->parent())
            {
                double distance = DBL_MAX;
                for (auto itr : goalLanes)
                {
                    distance = min(
                        distance,
                        headLane->lineSegment()->distance(
                            itr->lineSegment()->pointBegin()));
                }
                if (distance < altGoalDistance)
                {
                    altGoalLane     = headLane;
                    altGoalDistance = distance;
                }
            }

            // バックトレース
            // Backtrace
            searchStack.pop_back();
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        /*
         * 探索の継続
         *   下流レーンをランダム順でスタックに追加する．
         *
         * Continue searching
         *   Add downstream lanes to the stack in random order.
         */
        searchStack.pop_back();
        visited.push_back(headLane);

        unsigned int numNextLanes = headLane->nextLanes().size();
        vector<int>  order
            = _vehicle->randomNumberGenerator()->getShuffled(numNextLanes);

        for (unsigned int i = 0; i < numNextLanes; i++)
        {
            const Lane* nextLane = headLane->nextLane(order[i]);
            if (find(visited.begin(), visited.end(), nextLane) == visited.end())
            {
                searchStack.emplace_back(nextLane);
                lanePairs.insert(make_pair(nextLane, headLane));
            }
        }
    }

    //------------------------------------------------------------------
    // 探索に失敗した場合，代替ゴールがあればそれを採用
    // If the search failed, adopt the alternative goal if available.
    if (altGoalLane)
    {
        const Lane* downstream = altGoalLane;
        while (true)
        {
            result_lanes.push_back(downstream);
            if (downstream == startLane)
            {
                break;
            }
            else
            {
                downstream = lanePairs[downstream];
                continue;
            }
        }
        reverse(result_lanes.begin(), result_lanes.end());
    }

    return false;
}

//==============================================================================
bool LocalLaneRouter::_bfReverseSearchLocalRoute(
    vector<const Lane*>& farGoalLanes, vector<const Section*>& farWays,
    const Intersection* goalIntersection, vector<const Lane*>& result_lanes)
{
    result_lanes.clear();

    // 探索状況を保持するキュー
    // Queue that holds the search status
    deque<const Lane*> searchQueue;
    searchQueue.clear();
    searchQueue.insert(
        searchQueue.end(), farGoalLanes.begin(), farGoalLanes.end());

    // 探索済みの要素
    // Already visited element
    vector<const Lane*> visited;
    visited.clear();
    visited.insert(visited.end(), farGoalLanes.begin(), farGoalLanes.end());

    // 最後に探索が成功した単路
    // Last road segment where the search succeeded.
    const Section* lastSection = nullptr;
    bool           lastIsUp;

    while (true)
    {
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索終了
        // End of search
        if (searchQueue.empty())
        {
            break;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索の先頭が goalIntersection に到達したら保存
        // Save when the head of the search reaches goalIntersection
        const Lane* headLane = searchQueue.front();
        if (typeid(*(headLane->parent())) == typeid(Section))
        {
            lastSection = dynamic_cast<Section*>(headLane->parent());
            lastIsUp    = lastSection->isUp(headLane);
        }
        if (headLane->previousStraightLane()->parent() == goalIntersection)
        {
            result_lanes.push_back(headLane);
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索の継続
        // Continue searching
        else
        {
            for (auto itr : headLane->previousLanes())
            {
                if ((typeid(*(itr->parent())) == typeid(Intersection)
                     || find(farWays.begin(), farWays.end(), itr->parent())
                         != farWays.end())
                    && find(visited.begin(), visited.end(), itr)
                        == visited.end())
                {
                    searchQueue.push_back(itr);
                    visited.push_back(itr);
                }
            }
        }
        searchQueue.pop_front();

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        /*
         * この段階でキューが空になってしまった場合，最後の単路部の他のレーンを
         * 強制的にキューに加える
         *
         * If the queue is empty at this stage, forcibly add other lanes of the
         * last section to the queue.
         */
        if (result_lanes.empty() && searchQueue.empty())
        {
            for (auto itr :
                 lastSection->lanesFrom(lastSection->intersection(!lastIsUp)))
            {
                if (find(visited.begin(), visited.end(), itr) == visited.end())
                {
                    searchQueue.push_back(itr);
                    visited.push_back(itr);
                }
            }
        }
    }

    return !(result_lanes.empty());
}

//==============================================================================
void LocalLaneRouter::print(std::ostream& out) const
{
    static string lanePositionName[3] = {"left   ", "current", "right  "};

    stringstream oss;

    oss << "Lane Change Candidate Lane:" << endl;
    for (unsigned int i = 0; i < 3; i++)
    {
        oss << "\t" << lanePositionName[i] << ": "
            << (_targetLanes[i] ? _targetLanes[i]->id() : "NULL") << endl;
    }

    oss << "Route Match on Candidate Lane:" << endl;
    for (unsigned int i = 0; i < 3; i++)
    {
        const auto match = _routeMatch[i];
        oss << "\t" << lanePositionName[i] << ": "
            << (match == RouteMatch::Reached    ? "reached"
                : match == RouteMatch::Fallback ? "fallback"
                                                : "no path")
            << endl;
    }

    oss << "Number of Lane Change Required:" << endl;
    for (unsigned int i = 0; i < 3; i++)
    {
        oss << "\t" << lanePositionName[i] << ": " << _numLaneChangeRequired[i]
            << endl;
    }

    if (!(_desiredLocalRoute.empty()))
    {
        oss << "Desired Local Route:" << endl;
        for (unsigned int i = 0; i < _desiredLocalRoute.size(); i++)
        {
            oss << "\t" << _desiredLocalRoute[i]->id() << " in "
                << _desiredLocalRoute[i]->parent()->id() << endl;
        }
    }

    oss << "Route Incentives:" << endl;
    for (unsigned int i = 0; i < 3; i++)
    {
        oss << "\t" << lanePositionName[i] << ": " << _routeIncentives[i]
            << endl;
    }

    oss << "Speed Incentives:" << endl;
    for (unsigned int i = 0; i < 3; i++)
    {
        oss << "\t" << lanePositionName[i] << ": " << _speedIncentives[i]
            << endl;
    }

    oss << "Utility:" << endl;
    double maxUtil = 0.0;
    for (unsigned int i = 0; i < 3; i++)
    {
        if (_targetLanes[i])
        {
            oss << "\t" << lanePositionName[i] << ": " << _utilities[i] << endl;
            if (_utilities[i] > maxUtil)
            {
                maxUtil = _utilities[i];
            }
        }
    }
    if (maxUtil > AppMates::getGVManager().laneChange().coop)
    {
        oss << "\tCOOPERATIVE LANE CHANGE MODE" << endl;
    }
    else if (maxUtil > AppMates::getGVManager().laneChange().sync)
    {
        oss << "\tSYNCHRONIZED LANE CHANGE MODE" << endl;
    }
    else if (maxUtil > 0)
    {
        oss << "\tFREE LANE CHANGE MODE" << endl;
    }

    amu::msg::message(out, oss.str());
}

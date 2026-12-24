#include "RouteObservation.hpp"
#include "AppMates.hpp"
#include "Intersection.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"

void RouteObservation::failedSearch(
    const Intersection* from, const Intersection* goal)
{
    ++searchFailures;
    events.push_back({AppMates::getTimeManager().time(), "search_failed",
                      from, nullptr, goal, "no_route"});
}

void RouteObservation::changedGoal(
    const Intersection* previous, const Intersection* next)
{
    if (previous != next)
    {
        ++goalChanges;
        events.push_back({AppMates::getTimeManager().time(), "goal_changed",
                          previous, nullptr, next, "no_route"});
    }
}

void RouteObservation::localChoice(
    const Intersection* from, const Intersection* via,
    const Intersection* next, bool relaxed)
{
    // 同じ進入中に再計画しても，同じ緩和候補は一度だけ記録する．
    // Replanning the same relaxed choice on one approach is not a new choice.
    if (relaxed && next && next != _relaxedNext)
    {
        ++relaxedChoices;
        events.push_back({AppMates::getTimeManager().time(), "relaxed_choice",
                          from, via, next, "no_legal_candidate"});
    }
    _relaxedNext = relaxed ? next : nullptr;
}

void RouteObservation::enteredSection(
    const Intersection* from, const Intersection* via,
    const Section* section, const VehicleType& type)
{
    // 実際の流出方向で判定する．初期配置では転向はない．
    // Check the actual movement. Initial placement has no incoming turn.
    _relaxedNext = nullptr;
    const auto* next = section->anotherIntersection(via);
    const bool turnDenied = from && !via->permitsPassing(from, next, type);
    const bool sectionDenied
        = !section->permitsPassing(section->isUp(via, next), type);
    if (turnDenied || sectionDenied)
    {
        const char* reason = turnDenied
            ? (sectionDenied ? "turn+section" : "turn") : "section";
        ++prohibitedEntries;
        events.push_back({AppMates::getTimeManager().time(), "prohibited_entry",
                          from, via, next, reason});
    }
}

void RouteObservation::batteryDepleted()
{
    if (!stranded)
    {
        stranded = true;
        events.push_back({AppMates::getTimeManager().time(), "stranded",
                          nullptr, nullptr, nullptr, "battery_depleted"});
    }
}

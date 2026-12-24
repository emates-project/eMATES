#ifndef ROUTE_OBSERVATION_HPP
#define ROUTE_OBSERVATION_HPP

#include "Config.hpp"
#include <vector>

class Intersection;
class Section;
struct VehicleType;

/**
 * @~japanese 車両ごとの経路要求と実走の記録．経路選択には使用しない．
 * @~english  Per-vehicle observations, independent of routing decisions.
 */
struct RouteObservation
{
    explicit RouteObservation(const std::vector<const Intersection*>& gates)
        : requested(gates)
    {
    }

    struct Event
    {
        ulint               time;
        const char*         kind;
        const Intersection* from;
        const Intersection* via;
        const Intersection* to;
        const char*         reason;
    };

    void failedSearch(const Intersection* from, const Intersection* goal);
    void changedGoal(const Intersection* previous, const Intersection* next);
    void localChoice(
        const Intersection* from, const Intersection* via,
        const Intersection* next, bool relaxed);
    void enteredSection(
        const Intersection* from, const Intersection* via,
        const Section* section, const VehicleType& type);
    void batteryDepleted();

    // Only the owning vehicle appends events during parallel simulation steps.
    const std::vector<const Intersection*> requested;
    std::vector<Event> events;
    unsigned int searchFailures    = 0;
    unsigned int goalChanges       = 0;
    unsigned int relaxedChoices    = 0;
    unsigned int prohibitedEntries = 0;
    bool         stranded          = false;

private:
    const Intersection* _relaxedNext = nullptr;
};

#endif

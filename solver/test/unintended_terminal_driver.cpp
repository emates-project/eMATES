#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Route.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VehicleActor.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    class TerminalDriver : public AppCalc
    {
    public:
        bool inject(const std::string& mode)
        {
            if (mode == "deviation" || mode == "deviation_gates"
                || mode == "deviation_control" || mode == "deviation_loop"
                || mode == "deviation_charge" || mode == "deviation_closed")
            {
                return checkDeviation(mode);
            }
            if (mode != "early" && mode != "late" && mode != "approach"
                && mode != "arrival")
            {
                return false;
            }
            // Data1 の要求は 1→0→2。試験用に 0→3 への逸脱を作る。
            // Data1 requests 1→0→2. Exercise a deviation onto 0→3.
            const auto* map = _simulator->roadMap();
            const auto* origin = map->intersection("000001");
            const auto* junction = map->intersection("000000");
            const auto* goal = map->intersection("000002");
            const auto* other = map->intersection("000003");
            if (!origin || !junction || !goal || !other)
            {
                return false;
            }
            const auto* outgoing = junction->nextSection(other);
            if (!outgoing)
            {
                return false;
            }

            Route original;
            bool prepared = false;
            auto& clock = getTimeManager();
            const auto end = getGVManager().getMaxTime();
            while (clock.time() < end)
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    const auto* loc = vehicle->location();
                    auto* route = const_cast<VehicleGlobalRoute*>(vehicle->globalRoute());
                    if (!prepared)
                    {
                        if (loc->intersection() || !loc->section()
                            || loc->prevIntersection() != origin)
                        {
                            continue;
                        }
                        if (route->start() != origin || route->goal() != goal
                            || route->next(origin, junction) != goal)
                        {
                            return false;
                        }
                        original = route->route();
                        Route diverted;
                        diverted.addIntersection(origin);
                        diverted.addIntersection(junction);
                        diverted.addIntersection(other);
                        route->setRoute(diverted);
                        const_cast<VehicleActor*>(vehicle->actor())
                            ->setRequiresLocalReroute(true);
                        // early だけは目標を維持し、経路だけを変更する。
                        // In early mode only the path disagrees with the goal.
                        if (mode == "early")
                        {
                            return true;
                        }
                        route->setGates({origin, other});
                        prepared = true;
                        continue;
                    }

                    // 実際の走行で進路が確定した後に元の計画を復元する。
                    // Restore the plan after normal movement commits the exit.
                    // Do not move the vehicle or fabricate a lane connection.
                    if ((mode == "late" && loc->intersection() == junction
                         && junction->nextSection(loc->lane()) == outgoing)
                        || (mode == "approach" && loc->section() == outgoing
                            && loc->prevIntersection() == junction)
                        || (mode == "arrival" && loc->intersection() == other))
                    {
                        route->setGates({origin, goal});
                        route->setRoute(original);
                        return true;
                    }
                }
            }
            return false;
        }

    private:
        bool checkDeviation(const std::string& mode)
        {
            const bool withGates = mode == "deviation_gates";
            const bool closed = mode == "deviation_closed";
            const bool charging = mode == "deviation_charge" || closed;
            const bool control = mode == "deviation_control";
            const auto* map = _simulator->roadMap();
            const auto* origin = map->intersection("000000");
            const auto* junction = map->intersection("000001");
            const auto* front = map->intersection("000002");
            const auto* next = map->intersection("000003");
            const auto* goal = map->intersection("000004");
            const auto* branch = map->intersection("000013");
            const auto* wrong = map->intersection("000005");
            auto* station = charging ? map->intersection("000019") : nullptr;
            if (charging && !station)
            {
                return false;
            }
            if (!origin || !junction || !front || !next || !goal || !branch || !wrong)
            {
                return false;
            }
            const auto* outgoing = junction->nextSection(front);
            if (!outgoing)
            {
                return false;
            }
            std::vector<const Intersection*> gates {origin, goal};
            if (withGates)
            {
                gates = {origin, junction, next, goal};
            }

            bool injected = false;
            bool checked = false;
            int searches = 0;
            auto& clock = getTimeManager();
            const auto end = getGVManager().getMaxTime();
            while (clock.time() < end)
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    const auto* loc = vehicle->location();
                    const auto* route = vehicle->globalRoute();
                    auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                    if (route->gates() != gates || (charging && !ev)
                        || (!charging && ev && ev->isRunningToCharge()))
                    {
                        return false;
                    }
                    if (!injected)
                    {
                        if (loc->intersection() != junction
                            || junction->nextSection(loc->lane()) != outgoing)
                        {
                            continue;
                        }
                        // 1→2 への流出が確定した後、大域経路だけを差し替える。
                        // Change only the global path after committing to 1→2.
                        // Neither set reroute flags nor change the required gates.
                        if (route->next(junction, front) != next)
                        {
                            return false;
                        }
                        if (!control)
                        {
                            Route stale;
                            if (mode == "deviation_loop")
                            {
                                // The actual link appears later in the path.
                                stale.addIntersections({origin, junction, branch, junction,
                                                       front, next, goal}, 0.0);
                            }
                            else
                            {
                                stale.addIntersections({origin, junction, branch, wrong}, 0.0);
                            }
                            stale.setIsValid(true);
                            const_cast<VehicleGlobalRoute*>(route)->setRoute(stale);
                        }
                        if (charging)
                        {
                            ev->setRunningToCharge(true);
                            ev->setTargetCS(station);
                        }
                        searches = route->numRerouting();
                        injected = true;
                        continue;
                    }
                    if (!checked && loc->section() == outgoing
                        && loc->prevIntersection() == junction)
                    {
                        // 直進の代替選択だけでも4へ到達するため、最初の単路で検査する。
                        // A straight fallback also reaches 4. Inspect the first
                        // step on 1→2, before any later search can mask a miss.
                        if (!route->route().isValid() || !loc->nextLane()
                            || !front->containsLane(loc->nextLane())
                            || front->nextSection(loc->nextLane()) != front->nextSection(next))
                        {
                            std::cerr << "TERMINAL_DRIVER_WRONG_LANE" << std::endl;
                            return false;
                        }
                        if (charging)
                        {
                            if (closed)
                            {
                                return ev->targetCS() == goal
                                    && route->next(junction, front) == next
                                    && route->next(front, next) == goal
                                    && route->numRerouting() == searches;
                            }
                            // A feasible detour to 19 must survive. A fresh
                            // shortest-path choice would go straight to 4.
                            const auto* via = map->intersection("000016");
                            return via && ev->targetCS() == station
                                && route->next(junction, front) == next
                                && route->next(front, next) == via
                                && route->next(next, via) == station
                                && route->numRerouting() == searches;
                        }
                        if (route->next(junction, front) != next
                            || route->next(front, next) != goal
                            || route->numRerouting() != searches + (control ? 0 : 1)
                            || route->lastPassedGateIndex() != (withGates ? 1 : 0))
                        {
                            std::cerr << "TERMINAL_DRIVER_STALE_ROUTE 1->2" << std::endl;
                            return false;
                        }
                        std::cerr << "TERMINAL_DRIVER_REPAIRED 1->2->3->4" << std::endl;
                        if (!withGates)
                        {
                            return true;
                        }
                        checked = true;
                    }
                    if (checked && loc->intersection() == next)
                    {
                        return route->lastPassedGateIndex() == 2;
                    }
                }
            }
            return false;
        }
    };
}

int main(int argc, char* argv[])
{
    TerminalDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* mode = std::getenv("EMATES_TEST_INJECTION");
    if (!mode || !app.inject(mode))
    {
        std::cerr << "TERMINAL_DRIVER_SETUP_FAILED" << std::endl;
        return 2;
    }
    std::cerr << "TERMINAL_DRIVER_INJECTED " << mode << std::endl;
    const int status = app.batchRun();
    std::cerr << "TERMINAL_DRIVER_BATCH_RESULT=" << status << std::endl;
    return status;
}

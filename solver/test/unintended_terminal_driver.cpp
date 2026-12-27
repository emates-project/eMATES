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
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
    class TerminalDriver : public AppCalc
    {
    public:
        bool inject(const std::string& mode)
        {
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

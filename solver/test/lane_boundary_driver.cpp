#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../Lane.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include <algorithm>
#include <cstdlib>
#include <iostream>

namespace
{
    class LaneBoundaryDriver : public AppCalc
    {
    public:
        bool checkEntry()
        {
            auto& clock = getTimeManager();
            auto* map = _simulator->roadMap();
            const auto* junction = map->intersection("000002");
            const Lane* approach = nullptr;
            const Lane* connector = nullptr;
            while (clock.time() + clock.unit() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit())) return false;
                const auto& cars = getObjectManager().vehicles();
                if (cars.empty()) continue;
                if (cars.size() != 1) return false;
                auto* car = cars.front();
                const auto* loc = car->location();
                if (loc->section() && loc->section()->id() == "000001000002")
                {
                    if (!approach && std::getenv("EMATES_TEST_LATE_CHANGE"))
                    {
                        // Leave just 2 cm for the step starting a change. The
                        // vehicle must perceive the new path before crossing.
                        const_cast<VehicleLocation*>(loc)->setDistance(loc->lane()->length() - .02);
                    }
                    approach = loc->lane();
                    connector = loc->nextLane();
                    if (!connector) return false;
                    std::cerr << "APPROACH " << clock.time() << " " << approach->id()
                              << " " << connector->id() << " "
                              << car->decision()->isLaneChangeActive() << '\n';
                }
                else if (loc->intersection() == junction)
                {
                    // Check the connector selected before perception against
                    // the actual entry, independently of the abort warning.
                    std::cerr << "ENTER " << clock.time() << " " << loc->lane()->id() << '\n';
                    if (!approach || loc->prevLane() != approach || loc->lane() != connector
                        || car->decision()->isLaneChangeActive()) return false;
                    if (!_simulator->run(clock.time() + clock.unit())) return false;
                    // Lane registration from the entry step is now visible.
                    int count = 0;
                    bool onConnector = false;
                    for (const auto* bundle : map->laneBundles())
                    {
                        for (const auto& item : bundle->lanes())
                        {
                            const auto& agents = item.second->agents();
                            count += std::count(agents.begin(), agents.end(), car);
                            if (item.second == connector)
                            {
                                onConnector = agents.size() == 1 && agents.front() == car;
                            }
                        }
                    }
                    return count == 1 && onConnector;
                }
            }
            return false;
        }
    };
}

int main(int argc, char* argv[])
{
    LaneBoundaryDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    if (!app.checkEntry())
    {
        std::cerr << "Connector mismatch, duplicate lane registration or missing entry\n";
        return 2;
    }
    return app.batchRun();
}

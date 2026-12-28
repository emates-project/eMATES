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
#include <cmath>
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
            const bool positions = std::getenv("EMATES_TEST_SECTION_POSITIONS");
            const bool whole = std::getenv("EMATES_TEST_WHOLE_SECTION");
            bool stepped = false;
            while (clock.time() + clock.unit() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit())) return false;
                const auto& cars = getObjectManager().vehicles();
                if (cars.empty()) continue;
                if (cars.size() != 1) return false;
                auto* car = cars.front();
                const auto* loc = car->location();
                if (whole && loc->intersection() == map->intersection("000001")
                    && !loc->intersection()->containsLane(loc->nextLane()))
                {
                    // Prescribe a displacement through the complete A-B link.
                    // Keep the normal routing, sensing and lane registration.
                    approach = loc->nextLane();
                    const double gain = approach->length() + .25 + .27;
                    const double trip = loc->tripLength();
                    const double speed = car->velocity();
                    auto* behavior = const_cast<VehicleBehavior*>(car->behavior());
                    const_cast<VehicleLocation*>(loc)->setDistance(loc->lane()->length() - .25);
                    clock.increment();
                    map->renewRetainedAgentInformation();
                    behavior->setVelocity(gain / clock.unit());
                    const_cast<VehicleDecision*>(car->decision())->setDecidedAccel(0);
                    car->act();
                    car->postact();
                    _simulator->writeMonitorResult();
                    behavior->setVelocity(speed);
                    if (loc->intersection() != junction || loc->prevLane() != approach
                        || std::abs(loc->distance() - .27) > 1e-8
                        || std::abs(loc->tripLength() - trip - gain) > 1e-8
                        || approach->lastArrivalTime() != clock.time()
                        || loc->lane()->lastArrivalTime() != clock.time()) return false;
                    connector = loc->lane();
                }
                if (positions && loc->section() == map->section("000000000001"))
                {
                    const double center = car->bodyLength() / 2 + loc->tripLength();
                    if (std::abs(loc->distance() - center) > 1e-8
                        || std::abs(loc->distanceFromInflowBorder() - center) > 1e-8)
                        return false;
                }
                if (positions && loc->intersection() == map->intersection("000001")
                    && !loc->intersection()->containsLane(loc->nextLane()))
                {
                    // Prescribe the last 0.2 m of the connector, then advance
                    // by two 1 m steps independently of the following model.
                    const double trip = loc->tripLength();
                    const_cast<VehicleLocation*>(loc)->setDistance(loc->lane()->length() - .2);
                    for (int step = 1; step <= 2; ++step)
                    {
                        clock.increment();
                        map->renewRetainedAgentInformation();
                        const_cast<VehicleBehavior*>(car->behavior())->setVelocity(1. / clock.unit());
                        const_cast<VehicleDecision*>(car->decision())->setDecidedAccel(0);
                        car->act();
                        car->postact();
                        if (!loc->section() || std::abs(loc->distance() - (step - .2)) > 1e-8
                            || std::abs(loc->distanceFromInflowBorder() - loc->distance()) > 1e-8
                            || std::abs(loc->tripLength() - (trip + step)) > 1e-8
                            || loc->placementOffset() != 0) return false;
                    }
                    stepped = true;
                }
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
                    return count == 1 && onConnector && (!positions || stepped);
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

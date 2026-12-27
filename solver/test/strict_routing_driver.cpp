#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include <iomanip>
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../ObjectManager.hpp"
#include "../RandomNumberGenerator.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VehicleActor.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <set>
#include <string>
#include <vector>

namespace
{
    class StrictRoutingDriver : public AppCalc
    {
    public:
        bool prepareScenario(const std::string& mode)
        {
            if (mode == "advance_one_step")
            {
                return _simulator->run(getTimeManager().unit());
            }
            if (mode == "observe_progress")
            {
                // Inspect completed steps without changing any production RNG state.
                auto& clock = getTimeManager();
                const auto path = getGVManager().getString("RESULT_RUN_INFO_FILE");
                ulint previous = 0;
                while (clock.time() + clock.unit() < getGVManager().getMaxTime())
                {
                    if (!_simulator->run(clock.time() + clock.unit())) return false;
                    std::ifstream info(path);
                    ulint step, unit;
                    if (info >> step >> unit && step != previous)
                    {
                        if (step != clock.step() || unit != clock.unit()) return false;
                        std::cerr << "PUBLISHED_STEP " << step << std::endl;
                        previous = step;
                    }
                    for (auto* vehicle : getObjectManager().vehicles())
                    {
                        auto* rng = vehicle->randomNumberGenerator();
                        auto copy = rng->engine();
                        std::cerr << "RNG " << clock.step() << " " << vehicle->id()
                                  << " " << rng->numCalled() << " " << copy() << std::endl;
                    }
                }
                return true;
            }
            if (mode == "charge_wait" || mode == "charge_wait_200ms")
            {
                getTimeManager().setUnit(mode == "charge_wait" ? 100 : 200);
                return prepareChargingWait();
            }
            auto* map = _simulator->roadMap();
            const auto* junction = map->intersection("000010");
            bool up;
            auto* outgoing = map->section("000010", "000011", up);
            if (!junction || !outgoing)
            {
                return false;
            }

            // 試験の条件はステップ間でのみ変更する．
            // Change the test conditions only between simulation steps.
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
                    if (mode == "charge" || mode == "charge_denied")
                    {
                        auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                        auto* station = map->intersection("000011");
                        if (!ev || !station)
                        {
                            return false;
                        }
                        // 充電先を固定し，入庫後に出庫条件だけを変える．
                        // Fix the charging stop and change the exit rule after arrival.
                        if (loc->section() == outgoing && loc->prevIntersection() == junction)
                        {
                            ev->setTargetCS(station);
                            ev->setRunningToCharge(true);
                        }
                        if (loc->intersection() != station || !ev->isChargingInCS())
                        {
                            continue;
                        }
                        std::cerr << "STRICT_DRIVER_CHARGING 000011" << std::endl;
                        auto* exit = map->section("000011", "000012", up);
                        return exit && (mode == "charge" || deny(*exit, up, *ev));
                    }
                    if (mode == "reroute")
                    {
                        if (loc->section() == outgoing && !loc->intersection()
                            && loc->prevIntersection() == junction
                            && loc->lane() && outgoing->containsLane(loc->lane())
                            && loc->tripLength() > 0)
                        {
                            return requestReroute(*vehicle);
                        }
                        continue;
                    }
                    // 局所再探索の前，または流出車線の確定後に規制を変更する．
                    // Change the rule before local rerouting or after lane selection.
                    if (mode == "local")
                    {
                        if (!loc->section() || loc->intersection()
                            || loc->prevIntersection() != map->intersection("000001")
                            || loc->tripLength() <= 0)
                        {
                            continue;
                        }
                        std::cerr << "STRICT_DRIVER_APPROACH 000010" << std::endl;
                    }
                    else if (loc->intersection() != junction || loc->section()
                        || !loc->lane() || !junction->containsLane(loc->lane())
                        || !loc->nextLane() || !outgoing->containsLane(loc->nextLane())
                        || loc->tripLength() <= 0)
                    {
                        continue;
                    }
                    else
                    {
                        std::cerr << "STRICT_DRIVER_IN_INTERSECTION 000010" << std::endl;
                    }
                    return deny(*outgoing, up, *vehicle);
                }
            }
            return false;
        }

    private:
        bool prepareChargingWait()
        {
            auto* station = dynamic_cast<CSNodeFast*>(
                _simulator->roadMap()->intersection("000012"));
            auto& clock = getTimeManager();
            std::set<std::string> seen;
            std::vector<double> snapshot;
            while (station && clock.time() < getGVManager().getMaxTime())
            {
                // Capture the energy available before the decision step. The
                // first two vehicles occupy ports, and the third is waiting.
                if (seen.size() == 4)
                {
                    snapshot.clear();
                    for (const auto* queued : station->waitingVehicles())
                    {
                        snapshot.push_back(queued->batteryRemain());
                    }
                    for (auto* vehicle : getObjectManager().vehicles())
                    {
                        if (vehicle->id() == "000003")
                        {
                            snapshot.push_back(static_cast<VehicleEV*>(vehicle)->batteryRemain());
                        }
                    }
                }
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                // Set initial conditions once between steps. Leave admission,
                // delivery and the fourth EV's station search to the simulator.
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                    if (ev && ev->id() == "000003" && ev->targetCS())
                    {
                        std::cerr << "ENERGY_J" << std::setprecision(15);
                        for (double energy : snapshot)
                        {
                            std::cerr << " " << energy;
                        }
                        std::cerr << std::endl;
                        return snapshot.size() == 4;
                    }
                    if (!ev || !seen.insert(ev->id()).second)
                    {
                        continue;
                    }
                    const auto* body = static_cast<const VehicleEVBodyProperty*>(ev->body());
                    const double soc = seen.size() == 1 ? 0.62 : 0.78;
                    ev->addBatteryRemain(soc * body->batteryCapacityWs() - ev->batteryRemain());
                    ev->setRunningToCharge(true);
                    if (seen.size() < 4)
                    {
                        ev->setTargetCS(station);
                    }
                }
            }
            return false;
        }

        bool deny(Section& section, bool up, const Vehicle& vehicle)
        {
            const auto& type = *vehicle.body()->type();
            if (!section.permitsPassing(up, type))
            {
                return false;
            }
            section.addDeniedVehicleType(up, type);
            return !section.permitsPassing(up, type);
        }

        bool requestReroute(Vehicle& vehicle)
        {
            const auto* map = _simulator->roadMap();
            const auto* waypoint = map->intersection("000021");
            const auto& type = *vehicle.body()->type();
            bool upFrom10, upFrom22;
            const auto* from10 = map->section("000010", "000021", upFrom10);
            const auto* from22 = map->section("000022", "000021", upFrom22);
            if (!waypoint || !from10 || !from22
                || from10->permitsPassing(upFrom10, type)
                || from22->permitsPassing(upFrom22, type))
            {
                return false;
            }

            // 当初の要求を記録したまま経由地を追加し，通常の postact で再探索する．
            // Keep the recorded request intact and let postact run the search.
            auto* route = const_cast<VehicleGlobalRoute*>(vehicle.globalRoute());
            std::vector<const Intersection*> gates = route->gates();
            if (gates.size() < 2)
            {
                return false;
            }
            gates.insert(gates.end() - 1, waypoint);
            route->setGates(gates);
            const_cast<VehicleActor*>(vehicle.actor())->setRequiresReroute(true);
            std::cerr << "STRICT_DRIVER_REROUTE 000010->000011 via=000021 vehicle="
                      << vehicle.id() << " type=" << type
                      << " time_ms=" << getTimeManager().time()
                      << " trip_m=" << vehicle.location()->tripLength() << std::endl;
            return true;
        }
    };
}

int main(int argc, char* argv[])
{
    StrictRoutingDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* mode = std::getenv("EMATES_TEST_INJECTION");
    if (!app.prepareScenario(mode ? mode : ""))
    {
        // Distinguish a fixture error from a routing failure in batchRun().
        std::cerr << "STRICT_DRIVER_SETUP_FAILED" << std::endl;
        return 2;
    }
    const int status = app.batchRun();
    std::cerr << "STRICT_DRIVER_BATCH_RESULT=" << status << std::endl;
    return status;
}

#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../GVManager.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

namespace
{
    class ChargingTimelineDriver : public AppCalc
    {
    public:
        bool prepare(std::istream& scenario)
        {
            unsigned stepMs, pauseMs;
            std::array<double, 5> neededKWh;
            if (!(scenario >> stepMs >> pauseMs) || (stepMs != 100 && stepMs != 200))
            {
                return false;
            }
            for (auto& value : neededKWh)
            {
                if (!(scenario >> value) || value <= 0)
                {
                    return false;
                }
            }
            std::string target;
            const bool testEnergy = static_cast<bool>(scenario >> target);
            auto* station = dynamic_cast<CSNodeBase*>(
                _simulator->roadMap()->intersection(testEnergy ? target : "000012"));
            auto& clock = getTimeManager();
            clock.setUnit(stepMs);
            std::set<std::string> seen;
            while (station && clock.time() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                    if (!ev)
                    {
                        return false;
                    }
                    if (seen.insert(ev->id()).second)
                    {
                        // 初期不足量と充電先だけを固定し、走行中の消費は残す。
                        // Only set the initial deficit and destination. Driving
                        // changes the energy still needed at admission.
                        const auto* body = static_cast<const VehicleEVBodyProperty*>(ev->body());
                        const double energy = 0.8 * body->batteryCapacityWs()
                            - neededKWh.at(seen.size() - 1) * 3600000;
                        ev->addBatteryRemain(energy - ev->batteryRemain());
                        ev->setRunningToCharge(true);
                        ev->setTargetCS(station);
                    }
                    if (ev->waitingLineEntryTime() == clock.time())
                    {
                        // 入庫直前の公開値と到着時の残量から求めた給電時間を記録する。
                        // The simulator published this wait before the current
                        // step's admissions. Service uses the EV's arrival SOC.
                        std::cerr << "CS_ENTRY " << ev->id() << ' ' << clock.time()
                                  << ' ' << std::setprecision(12) << station->estimatedWaitingTime()
                                  << ' ' << station->chargingTimeForRouting(ev) << '\n';
                    }
                }
                if (testEnergy && station->waitingVehicles().size() == 2)
                {
                    return energySteps(*station);
                }
                // 2口に接続済みで、3台が待機した時点を使う。
                // Both ports must still be busy when the third waiter arrives.
                if (station->waitingVehicles().size() == neededKWh.size())
                {
                    return !pauseMs || pauseAndResume(*station, pauseMs);
                }
            }
            return false;
        }

    private:
        bool energySteps(CSNodeBase& station)
        {
            auto& clock = getTimeManager();
            // The first EV already received energy while the second approached.
            // Start the comparison at the current total and allow one step for hookup.
            const double initial = station.integratedCharge();
            if (initial <= 0)
            {
                std::cerr << "No integrated energy before the second EV arrived\n";
                return false;
            }
            int step = 0;
            for (double kw : {0., 5., 3., 0., 5., 5., 5.})
            {
                const auto line = station.waitingVehicles();
                if (step++ == 4)
                {
                    // Stagger the departures and require a partial final step for both.
                    if (line.size() != 2) return false;
                    double deficitJ = 100;
                    for (auto* ev : line)
                    {
                        const auto* body = static_cast<const VehicleEVBodyProperty*>(ev->body());
                        const double target = body->energyAtSOC(station.chargingTargetSOC());
                        ev->addBatteryRemain(target - deficitJ - ev->batteryRemain());
                        deficitJ += 500;
                    }
                }
                station.setOutPower(kw);
                double gain = 0;
                for (auto* ev : line) gain -= ev->batteryRemain();
                if (!_simulator->run(clock.time() + clock.unit())) return false;
                // EVs that completed charging in this step are still alive here.
                for (auto* ev : line) gain += ev->batteryRemain();
                std::cerr << "CS_ENERGY " << std::setprecision(16) << gain
                          << ' ' << station.instantaneousCharge()
                          << ' ' << station.integratedCharge() - initial << ' '
                          << station.waitingVehicles().size() << '\n';
            }
            return true;
        }

        bool pauseAndResume(CSNodeBase& station, unsigned pauseMs)
        {
            const auto line = station.waitingVehicles();
            std::vector<double> energies;
            for (auto* ev : line)
            {
                energies.push_back(ev->batteryRemain());
            }
            const auto power = station.outPower();
            station.setOutPower(0);
            auto& clock = getTimeManager();
            if (!_simulator->run(clock.time() + pauseMs)
                || !std::isinf(station.estimatedWaitingTime())
                || station.waitingVehicles() != line)
            {
                return false;
            }
            for (std::size_t i = 0; i < line.size(); ++i)
            {
                if (line[i]->batteryRemain() != energies[i]
                    || !std::isinf(station.chargingTimeForRouting(line[i])))
                {
                    return false;
                }
            }
            station.setOutPower(power);
            return _simulator->run(clock.time() + clock.unit())
                && std::isfinite(station.estimatedWaitingTime());
        }
    };
}

int main(int argc, char* argv[])
{
    ChargingTimelineDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* input = std::getenv("EMATES_TEST_INJECTION");
    std::istringstream scenario(input ? input : "");
    if (!app.prepare(scenario))
    {
        std::cerr << "Charging timeline setup or pause failed\n";
        return 2;
    }
    return app.batchRun();
}

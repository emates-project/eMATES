#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../GVManager.hpp"
#include "../LinkFlowRecord.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../VehicleActor.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include <iostream>
#include <map>
#include <vector>

namespace
{
    class StationFlowDriver : public AppCalc
    {
    public:
        bool checkFlow()
        {
            auto* map = _simulator->roadMap();
            auto* node = map->intersection("000019");
            if (!node || node->numNexts() != 2)
            {
                return false;
            }
            auto* station = dynamic_cast<const CSNodeFast*>(node);
            const int from = node->direction(map->intersection("000016"));
            if (from < 0)
            {
                return false;
            }
            const auto* flow = node->linkFlowRecord(from);
            auto& clock = getTimeManager();
            const ulint window = getGVManager().getNumeric("INTERVAL_RENEW_LINK_FLOW") * 1000;
            std::map<std::string, std::vector<const Intersection*>> itineraries;
            std::cout << "FLOW_TOPOLOGY " << (station ? int(station->deadend()) : -1) << '\n';
            while (clock.time() + clock.unit() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                // 比較する全車の初期残量を揃える。入退庫と走行は通常どおり。
                // Fix initial energy between steps. Leave travel and charging to the solver.
                for (auto* vehicle : getObjectManager().vehicles())
                {
                    auto* ev = dynamic_cast<VehicleEV*>(vehicle);
                    if (!ev)
                    {
                        continue;
                    }
                    // 絶対時刻の周期境界でも，待機・給電中は局所探索を要求しない。
                    // Neither request nor run a local search at a station tick.
                    if (clock.time() % 10000 == 0
                        && (ev->isWaiting() || ev->isChargingInCS()))
                    {
                        const auto* actor = ev->actor();
                        if (actor->periodicLocalRerouteReasons() || actor->localReroutesThisStep())
                        {
                            std::cerr << "Local search during a station stop\n";
                            return false;
                        }
                        // A charging vehicle also remains on the station's waiting list.
                        std::cout << "FLOW_IDLE "
                                  << (ev->isChargingInCS() ? "charging" : "waiting") << '\n';
                    }
                    // 選択・入庫・出庫を通じて必須ゲート列は不変。
                    // Track mandatory gates across selection, entry and departure.
                    const auto& gates = ev->globalRoute()->gates();
                    const auto it = itineraries.find(ev->id());
                    if (it == itineraries.end())
                    {
                        itineraries.emplace(ev->id(), gates);
                        const auto* body = static_cast<const VehicleEVBodyProperty*>(ev->body());
                        ev->addBatteryRemain(0.2 * body->batteryCapacityWs() - ev->batteryRemain());
                        ev->setRunningToCharge(true);
                        if (station && ev->globalRoute()->goal() == node)
                        {
                            // 終点での充電を指定し、選択戦略とは独立に終了を確認。
                            // Request service at the goal independently of CS selection.
                            ev->setTargetCS(node);
                        }
                    }
                    else if (it->second != gates)
                    {
                        std::cerr << "Mandatory gates changed for " << ev->id() << '\n';
                        return false;
                    }
                }
                // 観測窓の更新直前に台数、更新直後に旅行時間を読む。
                // Read counts just before the reset and times after the refresh.
                if ((clock.time() + clock.unit()) % window == 0)
                {
                    std::cout << "FLOW_COUNT " << flow->numOutflows(0)
                              << ' ' << flow->numOutflows(1) << '\n';
                }
                if (clock.time() % window == 0)
                {
                    std::cout << "FLOW_TIME " << flow->estimatedTravelTime(0)
                              << ' ' << flow->estimatedTravelTime(1)
                              << ' ' << flow->volumeInSection() << '\n';
                }
            }
            std::cout << "FLOW_SERVED " << (station ? station->servedEV() : 0) << '\n';
            return true;
        }
    };
}

int main(int argc, char* argv[])
{
    StationFlowDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    return app.checkFlow() ? app.batchRun() : 2;
}

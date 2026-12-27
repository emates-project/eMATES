#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../ObjectManager.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VehicleActor.hpp"
#include "../VehicleDecision.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
    class LocalReroutingDriver : public AppCalc
    {
    public:
        bool observe()
        {
            auto& clock = getTimeManager();
            // 最後のステップと出力は通常のバッチ処理に任せる。
            // Leave the final step and output to batchRun.
            while (clock.time() + clock.unit() < getGVManager().getMaxTime())
            {
                if (!_simulator->run(clock.time() + clock.unit()))
                {
                    return false;
                }
                for (const auto* vehicle : getObjectManager().vehicles())
                {
                    const auto* actor = vehicle->actor();
                    const auto* loc = vehicle->location();
                    // 要求理由と postact での実行数は別々に観測する。
                    // Read both the request mask and the actual postact count.
                    std::cout << "LOCAL_STEP " << clock.time() << ' '
                              << loc->startingTime() << ' '
                              << (loc->section() != nullptr) << ' '
                              << vehicle->decision()->isLaneChangeActive() << ' '
                              << static_cast<unsigned>(actor->periodicLocalRerouteReasons()) << ' '
                              << static_cast<unsigned>(actor->localReroutesThisStep()) << ' '
                              << vehicle->globalRoute()->numRerouting() << '\n';
                }
            }
            return true;
        }
    };
}

int main(int argc, char** argv)
{
    LocalReroutingDriver app;
    app.initialize(argc, argv, 1);
    const char* unit = std::getenv("EMATES_TEST_STEP_MS");
    if (!unit || (std::string(unit) != "100" && std::string(unit) != "200"))
    {
        return 2;
    }
    app.getTimeManager().setUnit(std::atoi(unit));
    app.getReadySimulator();
    return app.observe() ? app.batchRun() : 1;
}

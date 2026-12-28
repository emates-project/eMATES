// Observe completed ticks in the regression binary only.
#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Lane.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VirtualLeader.hpp"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>

class TrafficDriver : public AppCalc
{
public:
    int observe()
    {
        auto& clock = getTimeManager();
        const auto end = getGVManager().getMaxTime();
        std::ofstream out("motion.csv");
        out << std::setprecision(15);
        out << "ms,id,road,lane,x,length,room,speed,accel,front,changing\n";
        // Leave the last tick to the regular batch finalizer.
        while (clock.time() + clock.unit() < end)
        {
            if (!_simulator->run(clock.time() + clock.unit())) return 2;
            for (const auto* car : getObjectManager().vehicles())
            {
                const auto* loc = car->location();
                const auto* lane = loc->lane();
                if (!loc->section() || !lane) continue;
                out << clock.time() << ',' << car->id() << ',' << loc->section()->id()
                    << ',' << lane->id() << ',' << loc->distance() << ','
                    << car->bodyLength() << ',' << lane->length() - loc->distance()
                    << ',' << car->velocity() * 1000 << ',' << car->accel() * 1e6 << ',';
                for (const auto* leader : car->scene()->leaders())
                {
                    if (leader->vlType() == VirtualLeader::VEHICLE_FRONT)
                    {
                        out << leader->distance();
                        break;
                    }
                }
                out << ',' << (car->decision()->isLaneChangeActive()
                               || std::abs(loc->error()) > 1e-7) << '\n';
            }
        }
        out.close();
        return out ? batchRun() : 2;
    }
};

int main(int argc, char** argv)
{
    TrafficDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    return std::getenv("EMATES_TEST_OBSERVE") ? app.observe() : app.batchRun();
}

// Compare the trajectory and a copy of each vehicle's RNG without drawing from it.
#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Lane.hpp"
#include "../LaneBundle.hpp"
#include "../LaneTraversalTrace.hpp"
#include "../ObjectManager.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

class TraceDriver : public AppCalc
{
public:
    int runObserved()
    {
        auto& clock = getTimeManager();
        const auto end = getGVManager().getMaxTime();
        std::ofstream out("motion.txt");
        out << std::setprecision(17);
        while (clock.time() + clock.unit() < end)
        {
            if (!_simulator->run(clock.time() + clock.unit())) return 2;
            for (auto* car : getObjectManager().vehicles())
            {
                auto engine = car->randomNumberGenerator()->engine();
                const auto first = engine();
                const auto second = engine();
                const auto* lane = car->location()->lane();
                if (!lane) continue;
                out << clock.time() << ' ' << car->id() << ' ' << lane->parent()->id()
                    << ' ' << lane->id() << ' ' << car->location()->distance() << ' '
                    << car->velocity() << ' ' << first << ' ' << second << ' '
                    << car->localRouter()->entrySpeed() << ' ' << lane->length() << ' '
                    << car->actor()->clearanceStops() << ' '
                    << car->determiner()->nonpositiveGaps() << '\n';
            }
        }
        out.close();
        return out ? batchRun() : 2;
    }
};

// Keep the detector independent of whether the driving model still produces a loop.
static void replay()
{
    for (std::string scenario : {"miss", "abort", "wait", "via", "charge", "optional"})
    {
        LaneTraversalTrace trace;
        trace.enter(30600, "1", "2", "a", "-", 0, 0);
        for (int i = 0; i < 10; ++i)
        {
            trace.request(30600 + i * 100, "a", "b", "4", "-", scenario != "optional");
            trace.change(scenario == "wait" ? "gap" : "defer");
        }
        if (scenario == "abort" || scenario == "wait")
        {
            trace.change("start");
            trace.change(scenario == "abort" ? "abort" : "finish");
        }
        const bool charge = scenario == "charge";
        const bool via = scenario == "via";
        const std::string actual = via || scenario == "wait" ? "4" : "3";
        trace.enter(32700, "2", actual, "a", charge ? "3" : "-", 0, 0);
        if (scenario == "miss") trace.search(32700, "2", actual, true);
        trace.enter(65000, actual, "2", "a", "-", via, charge);
        trace.enter(90000, "2", "1", "a", "-", via, charge);
        trace.enter(106500, "1", "2", "b", "-", via, charge);
        trace.write(std::cout, scenario, "4", "4");
    }
}

int main(int argc, char** argv)
{
    if (argc == 2 && std::string(argv[1]) == "--replay")
    {
        replay();
        return 0;
    }
    TraceDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    return app.runObserved();
}

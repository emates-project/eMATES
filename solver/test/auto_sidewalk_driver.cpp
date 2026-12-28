#include "../AppCalc.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include <iostream>

struct SidewalkDriver : AppCalc
{
    int run()
    {
        auto* road = _simulator->roadMap()->section("000000000001");
        if (!road) return 1;
        std::cout << "\nSIDEWALKS";
        for (int end : {0, 1})
        {
            auto* node = road->intersection(end);
            std::cout << ' ' << road->numIn(end) + road->numOut(end)
                      << ' ' << road->sidewalkWidth(node, false)
                      << ' ' << road->sidewalkWidth(node, true);
        }
        std::cout << '\n';
        return batchRun();
    }
};

int main(int argc, char** argv)
{
    SidewalkDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    return app.run();
}

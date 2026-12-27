#include "../AppSim.hpp"
#include "../Simulator.hpp"
#include <autogl.h>
#include <cstdlib>

namespace
{
    class Inspection : public AppSim
    {
    public:
        bool hasInvalidLanes() const { return _simulator->failsLaneCheck(); }
    };
}

// Same setup as advmates-sim, followed by a real offscreen redraw.
void AutoGL_SetUp(int argc, char* argv[])
{
    Inspection app;
    app.initialize(argc, argv, 0);
    app.getReadySimulator();
    app.getReadyVisualizer();
    if (!app.hasInvalidLanes() || app.run() != EXIT_SUCCESS)
    {
        std::exit(EXIT_FAILURE);
    }
    AutoGL_ResizeView(256, 256);
    AutoGL_DrawView();
}

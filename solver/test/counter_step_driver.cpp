#include "../AppCalc.hpp"
#include "../TimeManager.hpp"

// Exercise real monitor setup at a non-default step without adding a CLI option.
int main(int argc, char** argv)
{
    AppCalc app;
    app.initialize(argc, argv, 1);
    app.getTimeManager().setUnit(50);
    app.getReadySimulator();
    return app.batchRun();
}

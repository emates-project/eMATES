// Observe completed ticks in the regression binary only.
#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Lane.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VehicleDeterminer.hpp"
#include "../VehicleLaneChangeDeterminer.hpp"
#include "../VirtualLeader.hpp"
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>

// Probe the actual car's parameters without modifying its state. Keep
// contact cases reproducible even when traffic no longer produces them.
static bool checkFollowing(const Vehicle* car, const Vehicle* other)
{
    const auto* d = car->determiner();
    const auto* body = car->body();
    const double brake = body->maxDeceleration();
    const double h = car->scene()->desiredHeadway();
    const double v = car->velocity();
    for (double dv : {0., v})
    {
        const double s = d->calcSafetyDistance(v, dv, h);
        for (double gap : {-4., 0., 1e-300, 1e-8, 30.})
        {
            const double actual = d->calcAcceleration(gap, dv, h);
            const double predicted = d->calcAcceleration(gap, s);
            if (!std::isfinite(actual) || !std::isfinite(predicted)
                || actual < brake || actual > body->maxAcceleration()
                || (gap <= 0 && (actual != brake || predicted != brake)))
                return false;
            if (gap == 30.)
            {
                const double free = 1 - std::pow(v / car->scene()->vMax(), 4);
                const double ratio = std::pow(s / gap, 2);
                if (std::abs(actual - std::max(brake,
                        body->maxAcceleration() * std::min(free, 1 - ratio))) > 1e-15
                    || std::abs(predicted - body->maxAcceleration() * (free - ratio)) > 1e-15)
                    return false;
            }
        }
    }
    const auto* lc = other->laneChangeDeterminer();
    return !lc->isGapAcceptable(0, other, car)
        && !lc->isGapAcceptable(-4, other, car)
        && (v > 0 || lc->isGapAcceptable(3, other, car));
}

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
            const auto& cars = getObjectManager().vehicles();
            for (const auto* car : cars)
            {
                const auto* loc = car->location();
                const auto* lane = loc->lane();
                if (!loc->section() || !lane) continue;
                if (cars.size() == 2 && car->scene()->vMax() > 0
                    && !checkFollowing(car, car == cars[0] ? cars[1] : cars[0]))
                {
                    std::cerr << "following check failed at " << clock.time()
                              << " ms for " << car->id() << std::endl;
                    return 2;
                }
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

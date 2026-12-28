#include "../AppCalc.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../Vehicle.hpp"
#include <cstdlib>
#include <iostream>
#include <string>

namespace
{
    // Notify the section through the real actor, without adding a tail
    // vehicle. This isolates the origin exclusion from the ordinary gap test.
    struct Changer : Vehicle
    {
        bool prepare(Section* section, const Lane* from, const Lane* to,
                     double position, const std::string& stage)
        {
            // Synthetic cars bypass the family loader. The completion check
            // needs the same m/ms² units as a configured passenger car.
            _body->setMaxAcceleration(3e-6);
            _location.setSection(section);
            _location.setLane(from);
            _location.setDistance(position);
            _localRoute.setTargetDirection(LanePosition::Left);
            _behavior.setLaneTo(to);
            _behavior.setDistanceTo(position);
            _decision.setIsLaneChangeRequired(true);
            _actor->notify();
            if (stage == "before") return true;

            _decision.setIsLaneChangeExecutable(true);
            _behavior.setErrorVelocity(0.001);
            _lcActor.act();
            if (!_decision.isLaneChangeActive() || _location.lane() != to
                || _behavior.laneTo() || _behavior.distanceTo() != 0) return false;
            if (stage == "active") return true;

            finish();
            return stage == "after" && !_decision.isLaneChangeActive();
        }

        void finish()
        {
            _behavior.setErrorVelocity(0.1);
            _lcActor.act();
        }
    };

    struct OriginDriver : AppCalc
    {
        bool check(const std::string& stage, double position)
        {
            auto* map = _simulator->roadMap();
            auto* section = map->section("000000000001");
            if (!section) return false;
            const auto lanes = section->lanesFrom(map->intersection("000000"));
            Changer changer;
            if (lanes.size() != 2
                || !changer.prepare(section, lanes[0], lanes[1], position, stage)
                || !_simulator->run(1000)) return false;

            // Two simultaneous requests can fill both lanes unless one is reserved.
            const auto& cars = getObjectManager().vehicles();
            const bool blocked = stage == "active" && position < 25;
            if (cars.size() != (blocked ? 1u : 2u)) return false;
            if (!blocked) return cars[0]->location()->lane() != cars[1]->location()->lane();
            if (cars[0]->location()->lane() != lanes[0]) return false;
            // The second vehicle is still queued and can enter once the change ends.
            changer.finish();
            return _simulator->run(1100) && getObjectManager().vehicles().size() == 2;
        }
    };
}

int main(int argc, char** argv)
{
    OriginDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* stage = std::getenv("EMATES_TEST_STAGE");
    const char* position = std::getenv("EMATES_TEST_POSITION");
    if (!stage || !position || !app.check(stage, std::stod(position)))
    {
        std::cerr << "Unexpected origin lane availability or queue release\n";
        return 2;
    }
    return app.batchRun();
}

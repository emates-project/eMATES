#include "charging_fixture.hpp"
#include "../Lane.hpp"
#include "../VehicleBehavior.hpp"
#include "../VehicleDecision.hpp"
#include "../VehicleLocation.hpp"
#include "../VehicleTypeManager.hpp"
#include <AmuLineSegment.hpp>
#include <fstream>
#include <iomanip>
#include <string>

namespace
{
    using namespace amu::geometry;

    // One flat lane longer than the entire trace. No junction or routing events.
    struct Track : Lane
    {
        Track()
            : Lane("00000001", nullptr, nullptr,
                   new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(20000, 0, 0)), nullptr)
        {
        }
        int beginDirection() const override { return 0; }
        int endDirection() const override { return 1; }
    };

    struct ReplayEV : VehicleEV
    {
        const VehicleEVBodyProperty& spec() const
        {
            return *static_cast<const VehicleEVBodyProperty*>(body());
        }

        void start(Track& track)
        {
            _location.setLane(&track);
            _behavior.setVelocity(0);
            addBatteryRemain(spec().energyAtSOC(0.8) - batteryRemain());
        }

        void follow(double kmh, int ms)
        {
            _decision.setDecidedAccel((kmh / 3600.0 - velocity()) / ms);
            act();
        }

        void checkStation(Track& track, CSNodeFast& station, charging_test::Checks& check)
        {
            const auto before = auxiliaryEnergy();
            const double initial = batteryRemain();
            _location.setIntersection(&station);
            setWaiting(true);
            act();
            track.renewAgentOrder();
            check.near(batteryRemain(), initial, "queue");
            setWaiting(false);
            setChargingInCS(true);
            act();
            track.renewAgentOrder();
            check.near(batteryRemain(), initial, "connection");
            act();
            track.renewAgentOrder();
            check.near(batteryRemain() - initial, 60.0 * AppMates::getTimeManager().unit(),
                       "charging without driving auxiliaries");
            check.near(auxiliaryEnergy().baseJ, before.baseJ, "station base load");
            check.near(auxiliaryEnergy().hvacJ, before.hvacJ, "station HVAC");
        }
    };
}

int main(int argc, char** argv)
{
    if (argc != 2 || (std::string(argv[1]) != "100" && std::string(argv[1]) != "200"))
    {
        return 1;
    }
    const int ms = std::stoi(argv[1]);
    AppMates app(3600000);
    charging_test::initialize(app);
    app.getGVManager().resetFlag("FLAG_GEN_EV", true);
    app.getGVManager().resetFlag("VEHICLE_VELOCITY_HISTORY_RECORD", false);
    if (!app.getVehicleTypeManager().prepareVehicleType()) return 1;
    auto& clock = app.getTimeManager();
    clock.setUnit(ms);
    charging_test::TypeGenerator generator;
    Track track;
    CSNodeFast station("000019", "1111", nullptr);
    charging_test::configure(station, 1, 60);
    ReplayEV car;
    generator._setVehicleBodyAttributes(&car, VehicleType(VehicleCategory::EV, 1));
    car.start(track);
    ReplayEV other;
    generator._setVehicleBodyAttributes(&other, VehicleType(VehicleCategory::EV, 2));
    std::ofstream("loads.txt") << std::setprecision(16) << car.accessoryPowerW()
                               << ' ' << other.accessoryPowerW() << '\n';
    std::ofstream capacity("capacity.txt");
    capacity << std::setprecision(16)
             << car.spec().nominalBatteryCapacityWs() << ' ' << car.spec().batteryCapacityWs()
             << ' ' << other.spec().nominalBatteryCapacityWs() << ' ' << other.spec().batteryCapacityWs()
             << ' ' << car.batteryRemain() << ' ' << car.SOC() << '\n';

    std::ofstream log("steps.txt");
    log << std::setprecision(16);
    double previous, next;
    if (!(std::cin >> previous)) return 1;
    while (std::cin >> next)
    {
        for (int elapsed = ms; elapsed <= 1000; elapsed += ms)
        {
            clock.increment();
            car.follow(previous + (next - previous) * elapsed / 1000.0, ms);
            track.renewAgentOrder();
            const auto change = car.lastBatteryChange();
            log << clock.time() << ' ' << car.velocity() * 3600 << ' '
                << car.location()->tripLength() << ' ' << car.accessory() << ' '
                << change.deltaJ << ' ' << change.rejectedJ << ' ' << change.unmetJ
                << ' ' << car.batteryRemain() << '\n';
        }
        previous = next;
    }
    log.close();
    capacity << car.SOC() << '\n';
    const auto& energy = car.auxiliaryEnergy();
    std::ofstream("components.txt") << std::setprecision(16) << car.hasSplitAuxiliary()
        << ' ' << energy.baseJ << ' ' << energy.hvacJ << ' ' << energy.stoppedBaseJ
        << ' ' << energy.stoppedHvacJ << '\n';
    charging_test::Checks check;
    car.checkStation(track, station, check);
    return std::cin.eof() && log && !check.failures ? 0 : 1;
}

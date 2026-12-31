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
            check.expect(stepEnergy().kind == StepEnergy::Kind::None, "queue clears road step");
            setWaiting(false);
            setChargingInCS(true);
            act();
            track.renewAgentOrder();
            check.near(batteryRemain(), initial, "connection");
            check.expect(stepEnergy().kind == StepEnergy::Kind::None, "no sample on connection");
            const double forecast = station.chargingTimeForRouting(this);
            auto& clock = AppMates::getTimeManager();
            const int ms = clock.unit();
            clock.increment();
            act();
            track.renewAgentOrder();
            check.near(batteryRemain() - initial, spec().chargingPowerKW(initial, station.batteryPowerKW()) * ms,
                       "charging without driving auxiliaries");

            // Use the same charging step through the final partial tick. Calling
            // act() at completion would require a road network for departure.
            const auto delivery = [&]() {
                const auto step = stepEnergy();
                check.expect(step.kind == StepEnergy::Kind::Station, "station sample");
                check.near(step.netRoadJ(), 0, "charging is not driving");
                check.near(step.acceptedRegenJ(), 0, "charging is not recovery");
                check.near(step.change.deltaJ, step.station.batteryJ, "station battery gain");
                return step.station;
            };
            auto total = delivery();
            int elapsedMs = ms;
            bool complete = false;
            while (!complete && elapsedMs < 3600000)
            {
                clock.increment();
                complete = station.applyChargingStep(this);
                elapsedMs += ms;
                const auto step = delivery();
                total.inputJ += step.inputJ;
                total.batteryJ += step.batteryJ;
                total.lossJ += step.lossJ;
            }
            check.expect(complete, "recharge did not finish within one hour");
            check.near(SOC(), 0.8, "restore starting SoC");
            check.near(auxiliaryEnergy().baseJ, before.baseJ, "station base load");
            check.near(auxiliaryEnergy().hvacJ, before.hvacJ, "station HVAC");
            std::ofstream("recharge.txt") << std::setprecision(16)
                << total.inputJ << ' ' << total.batteryJ << ' ' << total.lossJ << ' '
                << forecast << ' ' << elapsedMs / 1000.0 << ' ' << batteryRemain() << '\n';
        }
    };
}

int main(int argc, char** argv)
{
    if ((argc != 2 && argc != 4) || (std::string(argv[1]) != "100" && std::string(argv[1]) != "200"))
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
    if (argc == 4)
    {
        using Basis = CSNodeBase::PowerBasis;
        const std::string basis = argv[2];
        if (basis != "AC" && basis != "BATTERY") return 1;
        if (!station.setChargingConversion(basis == "AC" ? Basis::AC : Basis::Battery,
                                           std::stod(argv[3]))) return 1;
    }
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
    std::ofstream drivetrain("drivetrain.txt");
    drivetrain << std::setprecision(16);
    double previous, next;
    if (!(std::cin >> previous)) return 1;
    while (std::cin >> next)
    {
        for (int elapsed = ms; elapsed <= 1000; elapsed += ms)
        {
            clock.increment();
            car.follow(previous + (next - previous) * elapsed / 1000.0, ms);
            track.renewAgentOrder();
            const auto step = car.stepEnergy();
            if (!step.hasRoadSample() || step.station.batteryJ != 0) return 1;
            const auto change = step.change;
            log << clock.time() << ' ' << car.velocity() * 3600 << ' '
                << car.location()->tripLength() << ' ' << car.accessory() << ' '
                << change.deltaJ << ' ' << change.rejectedJ << ' ' << change.unmetJ
                << ' ' << car.batteryRemain() << ' ' << step.netRoadJ()
                << ' ' << step.acceptedRegenJ() << ' ' << step.batteryRegenJ() << '\n';
            const auto drive = step.drive;
            drivetrain << drive.wheelJ << ' ' << drive.propulsionJ << ' ' << drive.convertedJ
                       << ' ' << drive.recoveredJ << ' ' << drive.auxiliaryJ << ' '
                       << drive.limitedJ() << ' ' << drive.auxiliaryFromRegenJ() << '\n';
        }
        previous = next;
    }
    log.close();
    drivetrain.close();
    capacity << car.SOC() << '\n';
    const auto& energy = car.auxiliaryEnergy();
    std::ofstream("components.txt") << std::setprecision(16) << car.hasSplitAuxiliary()
        << ' ' << energy.baseJ << ' ' << energy.hvacJ << ' ' << energy.stoppedBaseJ
        << ' ' << energy.stoppedHvacJ << '\n';
    charging_test::Checks check;
    car.checkStation(track, station, check);
    return std::cin.eof() && log && drivetrain && !check.failures ? 0 : 1;
}

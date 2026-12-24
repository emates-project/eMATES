#pragma once

#include "../AppMates.hpp"
#include "../CSNodeBase.hpp"
#include "../GVInitializer.hpp"
#include "../GVManager.hpp"
#include "../RandomSeedManager.hpp"
#include "../TimeManager.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVActor.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include <cmath>
#include <iostream>

namespace charging_test
{
    constexpr double joulesPerKWh = 3600000.0;

    inline void initialize(AppMates& app)
    {
        app.getGVManager().setNewFlag("FLAG_VERBOSE", false);
        GVInitializer::initialize("./", 1);
        app.getRandomSeedManager().setGlobalSeed(1);
        app.getTimeManager().setUnit(100);
    }

    inline void configure(CSNodeBase& station, int places, double ratingKW)
    {
        // Standalone stations have no road builder or direction table.
        station.setRDTable(nullptr);
        station.setCapacity(places);
        station.setRatingPower(ratingKW);
        station.initCharge();
    }

    // Keep the station alive until all its vehicles have been destroyed.
    struct EV : VehicleEV
    {
        void prepare(CSNodeBase& station, double capacityKWh, double energyKWh)
        {
            _body->setType(VehicleType(VehicleCategory::EV, 1));
            static_cast<VehicleEVBodyProperty*>(_body.get())->setEVspec(
                1500, capacityKWh * joulesPerKWh, 2.2, 0.3, 0.01, 0.9, 8.0);
            _location.setIntersection(&station);
            addBatteryRemain(energyKWh * joulesPerKWh - batteryRemain());
        }

        double chargeStepJ()
        {
            const double before = batteryRemain();
            static_cast<VehicleEVActor*>(_actor.get())->charge();
            return batteryRemain() - before;
        }
    };

    // Keep checks active in Release and reject NaN even in tolerance tests.
    struct Checks
    {
        int failures = 0;

        void expect(bool ok, const char* label)
        {
            if (!ok)
            {
                ++failures;
                std::cerr << label << '\n';
            }
        }

        void near(double value, double expected, const char* label)
        {
            if (!std::isfinite(value) || std::abs(value - expected) > 1e-6)
            {
                ++failures;
                std::cerr << label << ": got " << value
                          << ", expected " << expected << '\n';
            }
        }
    };
}

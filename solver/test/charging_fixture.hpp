#pragma once

#include "../AppMates.hpp"
#include "../CSNodeBase.hpp"
#include "../CSNodeFast.hpp"
#include "../GVInitializer.hpp"
#include "../GVManager.hpp"
#include "../RandomSeedManager.hpp"
#include "../TimeManager.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVActor.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include "../VehicleGenerator.hpp"
#include <cmath>
#include <iostream>

namespace charging_test
{
    constexpr double joulesPerKWh = 3600000.0;

    // Use the production type-to-vehicle copy without generating network traffic.
    struct TypeGenerator : VehicleGenerator
    {
        TypeGenerator() : VehicleGenerator(nullptr) {}
        using VehicleGenerator::_setVehicleBodyAttributes;
    };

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
        using VehicleEV::CostStrategy;
        using VehicleEV::MAX_COST;

        // Keep the road contribution fixed when testing station terms.
        CSCost cost(double road, const Intersection& target, CostStrategy strategy)
        {
            return _costWithCharging(road, &target, strategy);
        }

        void prepare(CSNodeBase& station, double capacityKWh, double energyKWh,
                     double usableKWh = 0)
        {
            _body->setType(VehicleType(VehicleCategory::EV, 1));
            auto* body = static_cast<VehicleEVBodyProperty*>(_body.get());
            body->setEVspec(
                1500, capacityKWh * joulesPerKWh, 2.2, 0.3, 0.01, 0.9, 8.0);
            if (usableKWh > 0) body->setUsableBatteryCapacityWs(usableKWh * joulesPerKWh);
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

    // A pair of occupied ports with 9 and 1 kWh remaining, in either order.
    // The optional waiting EV needs 1 kWh. Requesters are never registered.
    struct FastPorts
    {
        CSNodeFast station {"000019", "1111", nullptr};
        EV first, second, waiter;

        FastPorts()
        {
            configure(station, 2, 60);
        }

        void fill(bool reverse = false)
        {
            first.prepare(station, 50, reverse ? 39 : 31);
            second.prepare(station, 50, reverse ? 31 : 39);
            station.addEV(&first);
            station.addEV(&second);
        }

        void enqueue(EV& ev, double requiredKWh)
        {
            ev.prepare(station, 50, 40 - requiredKWh);
            station.addEV(&ev);
        }

        void enqueue()
        {
            enqueue(waiter, 1);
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

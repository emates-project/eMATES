/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "../SitePower.hpp"
#include "../ChargingQuantity.hpp"
#include "charging_fixture.hpp"
#include "../CSNodeNormal.hpp"
#include "../LaneInIntersection.hpp"
#include <thread>

using namespace charging_test;

namespace
{
    struct Car : EV
    {
        void join(CSNodeNormal& station, Lane& lane)
        {
            prepare(station, 50, 10);
            _location.setLane(&lane);
            station.addEV(this);
        }

        void curve(const std::shared_ptr<ev_energy::ChargingCurve>& value)
        {
            static_cast<VehicleEVBodyProperty*>(_body.get())->setChargingCurve(value);
        }
    };

    // 給電関数を直接呼ばず、接続直後の行動と次刻みでの配分を照合する。
    // Exercise the actor's connection delay, which charge() alone bypasses.
    void firstDelivery(Checks& check, bool capped)
    {
        using namespace amu::geometry;
        CSNodeNormal station("000004", "11", nullptr);
        configure(station, 2, 10);
        if (capped) station.setSitePowerKW(10);
        LaneInIntersection lane("00000001", nullptr, nullptr,
            new AmuLineSegment(AmuPoint(0, 0, 0), AmuPoint(10, 0, 0)), &station);
        Car a, b, waiter;
        auto next = [&] {
            lane.renewAgentOrder();
            AppMates::getTimeManager().increment();
            station.initCharge();
        };
        a.join(station, lane);
        next();
        a.act();
        check.near(station.instantaneousCharge(), capped ? 1000 : 0,
                   "first snapshot pays immediately only with a site limit");
        next();
        a.act();
        check.near(station.instantaneousCharge(), 1000, "10 kW for 100 ms");
        if (!capped) return;

        b.join(station, lane);
        waiter.join(station, lane);
        station.applyChargingStep(&b);
        check.near(station.instantaneousCharge(), 1000, "arrival after snapshot gets no share");
        const double before = b.batteryRemain();
        next();
        b.act();
        a.act();
        waiter.act();
        check.near(b.batteryRemain() - before, 500, "new peer consumes first share");
        check.near(station.instantaneousCharge(), 1000, "one continuing and one new EV");

        station.removeEV(&a);
        check.expect(waiter.isChargingInCS(), "promoted waiter");
        const double initial = waiter.batteryRemain();
        next();
        waiter.act();
        b.act();
        check.near(waiter.batteryRemain() - initial, 500, "no extra delay after handoff");
        check.near(station.instantaneousCharge(), 1000, "full site power after handoff");
    }

    void settlement(Checks& check)
    {
        firstDelivery(check, false);
        firstDelivery(check, true);
        FastPorts f;
        auto& cs = f.station;
        f.fill();
        f.enqueue();
        check.expect(!cs.setSitePowerKW(-1) && !cs.setSitePowerKW(NAN)
                     && !cs.setSitePowerKW(INFINITY), "reject invalid site kW");
        check.expect(cs.setSitePowerKW(90), "limit site");
        for (int reverse = 0; reverse < 3; ++reverse)
        {
            const double a = f.first.batteryRemain(), b = f.second.batteryRemain();
            cs.initCharge();
            check.near(cs.instantaneousCharge(), 0, "clear previous deliveries");
            if (reverse == 2)
            {
                std::thread other([&] { cs.applyChargingStep(&f.first); });
                cs.applyChargingStep(&f.second);
                other.join();
            }
            else
            {
                cs.applyChargingStep(reverse ? &f.second : &f.first);
                cs.applyChargingStep(reverse ? &f.first : &f.second);
            }
            cs.applyChargingStep(&f.first);
            check.near(f.first.batteryRemain() - a, 4500, "45 kW once");
            check.near(f.second.batteryRemain() - b, 4500, "45 kW peer");
            check.near(cs.instantaneousCharge(), 9000, "90 kW site");
            cs.integrated(cs.instantaneousCharge());
        }
        check.near(cs.integratedCharge(), 27000, "three ticks");
        cs.initCharge();
        cs.removeEV(&f.first);
        cs.applyChargingStep(&f.second);
        cs.applyChargingStep(&f.waiter);
        check.near(cs.instantaneousCharge(), 4500, "no double grant after handoff");
        cs.initCharge();
        cs.applyChargingStep(&f.second);
        cs.applyChargingStep(&f.waiter);
        check.near(cs.instantaneousCharge(), 9000, "new handoff starts next tick");
        cs.setSitePowerKW(0);
        cs.initCharge();
        cs.applyChargingStep(&f.waiter);
        check.near(cs.instantaneousCharge(), 0, "no stale allocation");
        check.expect(!cs.availableForCharging() && f.waiter.isChargingInCS(), "pause holds port");
    }

    void partialRequests(Checks& check)
    {
        struct Customer : EV
        {
            void start(CSNodeFast& station, double kWh, double seconds, double yen)
            {
                prepare(station, 50, 10);
                setTargetCS(&station);
                _quantity.enabled = _quantity.feasible = true;
                _quantity.targetJ = (10 + kWh) * joulesPerKWh;
                _quantity.requestJ = kWh * joulesPerKWh;
                _quantity.pricePerKWh = 40;
                _quantity.budgetYen = yen;
                _quantity.maxSeconds = seconds;
                station.addEV(this);
            }
        };
        for (int mode = 0; mode < 4; ++mode)
        {
            CSNodeFast cs("000019", "1111", nullptr);
            configure(cs, 1, 60);
            cs.setSitePowerKW(90);
            Customer car;
            car.start(cs, mode == 0 ? 5 : 30, mode == 2 ? 60 : 0, mode == 3 ? 40 : 0);
            cs.renewEstimatedWaitingTime();
            const double seconds = mode == 0 ? 300 : mode == 1 ? 1800 : 60;
            check.near(cs.estimatedWaitingTime(), seconds, "target, budget or time release");
            check.near(car.batteryRemain(), 10 * joulesPerKWh, "prediction leaves live plan");
            int tick = 0;
            do
            {
                cs.initCharge();
                ++tick;
            } while (!cs.applyChargingStep(&car) && tick <= 18000);
            check.near(tick * 0.1, seconds, "predicted and measured release");
        }
    }

    void forecast(Checks& check)
    {
        FastPorts f;
        auto& cs = f.station;
        cs.setSitePowerKW(90);
        f.enqueue(f.first, 1);
        f.enqueue(f.second, 4);
        cs.renewEstimatedWaitingTime();
        check.near(cs.estimatedWaitingTime(), 80, "first port at 80 s");
        check.near(cs.chargingTimeForRouting(&f.first), 80, "first service");
        check.near(cs.chargingTimeForRouting(&f.second), 260, "second after redistribution");
        f.waiter.prepare(cs, 50, 39);
        check.near(cs.chargingTimeForRouting(&f.waiter), 80, "candidate service excludes wait");
        const auto& body = *static_cast<const VehicleEVBodyProperty*>(f.waiter.body());
        check.near(cs.arrivalCharge(body, 39 * joulesPerKWh, 40 * joulesPerKWh).seconds,
                   80, "candidate at arrival SOC");
        auto& gv = AppMates::getGVManager();
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", true);
        check.near(cs.arrivalCharge(body, 39 * joulesPerKWh, 40 * joulesPerKWh).seconds,
                   60, "no hidden occupancy in delayed candidate estimate");
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", false);
        check.near(f.first.batteryRemain(), 39 * joulesPerKWh, "forecast keeps battery");
        check.expect(cs.waitingVehicles().size() == 2, "forecast keeps membership");
        int first = 0, second = 0;
        for (int step = 1; step <= 2601 && !second; ++step)
        {
            cs.initCharge();
            if (!first && cs.applyChargingStep(&f.first))
            {
                first = step;
                cs.removeEV(&f.first);
            }
            if (cs.applyChargingStep(&f.second)) second = step;
            check.expect(cs.instantaneousCharge() <= 9000.000001, "no site cap overshoot");
        }
        check.expect(first == 800 && second == 2600, "80 s and 260 s at 100 ms");
    }

    void sharedTimeLimit(Checks& check)
    {
        using namespace charging_quantity;
        FastPorts f;
        auto& cs = f.station;
        f.second.prepare(cs, 50, 10);
        const auto& body = *static_cast<const VehicleEVBodyProperty*>(f.second.body());
        Policy policy {40, 20, .8, .56, 60, 0, 0};
        Demand leg;
        leg.consume(6 * kWh);
        auto candidates = [&] {
            const double arrival = f.second.batteryRemain();
            const auto gain = cs.arrivalCharge(body, arrival, 50 * kWh, policy.maxSeconds);
            return proposals(policy, 50 * kWh, arrival, 3 * kWh, cs.batteryPowerKW(),
                             1, leg, body.chargingCurve(), arrival + gain.joules);
        };
        auto request = [&] {
            const auto plans = candidates();
            return plans.size() == 1 ? plans.front().requestJ / kWh : -1.;
        };
        check.near(request(), 1, "60 kW for 60 seconds without a site cap");
        cs.setSitePowerKW(60);
        check.near(request(), 1, "single arrival at capped station");
        f.enqueue(f.first, 4);
        // 1 kWh would take 120 s. Preserve the feasible partial request instead.
        check.near(request(), .5, "30 kW shared for 60 seconds");
        check.near(cs.arrivalCharge(body, 10 * kWh, 10.5 * kWh).seconds,
                   60, "bounded target survives route replay");
        auto& gv = AppMates::getGVManager();
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", true);
        check.near(request(), 1, "delayed estimates ignore unpublished peers");
        gv.resetFlag("FLAG_DELAYED_CS_WAIT_INFO", false);
        policy.budgetYen = 10;
        check.near(request(), .25, "budget can be tighter than shared power");
        policy.budgetYen = 0;
        leg.consume(1.6 * kWh);
        check.expect(candidates().empty(), "time limit cannot violate onward reserve");
        const double before = f.second.batteryRemain();
        cs.addEV(&f.second);
        for (int i = 0; i < 600; ++i)
        {
            cs.initCharge();
            cs.applyChargingStep(&f.first);
            cs.applyChargingStep(&f.second);
        }
        check.near(f.second.batteryRemain() - before, .5 * kWh, "actual shared delivery in 60 s");
    }

    void withinTick(Checks& check)
    {
        FastPorts ports;
        auto& cs = ports.station;
        cs.setSitePowerKW(90);
        ports.enqueue(ports.first, 2250 / joulesPerKWh);
        ports.enqueue(ports.second, 1);
        cs.renewEstimatedWaitingTime();
        check.near(cs.chargingTimeForRouting(&ports.first), 0.05, "ends halfway through tick");
        check.near(cs.estimatedWaitingTime(), 0.1, "handoff waits for tick");
        cs.initCharge();
        check.expect(cs.applyChargingStep(&ports.first), "partial final tick");
        cs.applyChargingStep(&ports.second);
        check.near(ports.second.lastChargingEnergy().inputJ, 5250, "45 then 60 kW");
        check.near(cs.instantaneousCharge(), 7500, "no delivery after target");
    }

    void curveBoundary(Checks& check)
    {
        CSNodeFast cs("000019", "1111", nullptr);
        configure(cs, 2, 60);
        cs.setSitePowerKW(90);
        Car a, b, waiter;
        auto curve = std::make_shared<ev_energy::ChargingCurve>();
        curve->add(0, 60);
        curve->add(0.78, 30);
        a.prepare(cs, 50, 38);
        a.curve(curve);
        b.prepare(cs, 50, 36);
        cs.addEV(&a);
        cs.addEV(&b);
        // 80 s at 45 kW, then 120 s at 30 kW. Peer speeds up at 80 s.
        check.near(cs.chargingTimeForRouting(&a), 200, "acceptance changes at 39 kWh");
        check.near(cs.chargingTimeForRouting(&b), 260, "peer gets remaining 60 kW");
        waiter.prepare(cs, 50, 39);
        cs.addEV(&waiter);
        cs.renewEstimatedWaitingTime();
        check.near(cs.estimatedWaitingTime(), 280, "FIFO promotion changes next release");
        cs.setSitePowerKW(0);
        cs.renewEstimatedWaitingTime();
        check.expect(std::isinf(cs.estimatedWaitingTime()), "all ports paused");
    }

    void conversion(Checks& check)
    {
        CSNodeNormal cs("000003", "11", nullptr);
        configure(cs, 2, 60);
        cs.setChargingConversion(CSNodeBase::PowerBasis::AC, 0.9);
        cs.setSitePowerKW(90);
        Car a, b;
        a.prepare(cs, 50, 39);
        b.prepare(cs, 50, 35);
        cs.addEV(&a);
        cs.addEV(&b);
        cs.initCharge();
        cs.applyChargingStep(&a);
        cs.applyChargingStep(&b);
        check.near(cs.instantaneousCharge(), 8100, "AC conversion");
        check.near(a.lastChargingEnergy().inputJ + b.lastChargingEnergy().inputJ, 9000,
                   "AC input matches site limit");
        auto curve = std::make_shared<ev_energy::ChargingCurve>();
        curve->add(0, 20);
        a.curve(curve);
        cs.initCharge();
        cs.applyChargingStep(&b);
        cs.applyChargingStep(&a);
        check.near(cs.instantaneousCharge(), 7400, "20 kW vehicle plus 54 kW battery port");
        check.near(a.lastChargingEnergy().inputJ * 0.9, 2000, "vehicle bound after conversion");
    }
}

int main()
{
    AppMates app(3600000);
    initialize(app);
    Checks check;
    settlement(check);
    conversion(check);
    forecast(check);
    curveBoundary(check);
    withinTick(check);
    sharedTimeLimit(check);
    partialRequests(check);
    using site_power::allocate;
    const std::vector<double> pair{60, 60};
    check.expect(allocate({60}, 90) == std::vector<double>{60}, "single port");
    check.expect(allocate(pair, 90) == std::vector<double>({45, 45}), "equal shares");
    check.expect(allocate({20, 60}, 90) == std::vector<double>({20, 60}), "acceptance limit");
    check.expect(allocate({60, 20}, 90) == std::vector<double>({60, 20}), "reverse order");
    check.expect(allocate(pair) == pair, "unlimited");
    check.expect(allocate(pair, 0) == std::vector<double>({0, 0}), "paused");
    check.expect(allocate({60, 5, 0, 15, 60}, 90)
                 == std::vector<double>({35, 5, 0, 15, 35}), "redistribution in stages");
    check.expect(allocate({}, 40).empty(), "empty station");
    return check.failures ? 1 : 0;
}

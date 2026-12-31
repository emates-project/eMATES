/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "../SitePower.hpp"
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

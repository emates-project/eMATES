#include "charging_fixture.hpp"
#include "../CSNodeNormal.hpp"
#include "../EVRouteLabels.hpp"
#include "../EVRouteForecast.hpp"
#include "../LaneInSection.hpp"
#include "../LinkFlowRecord.hpp"
#include "../Section.hpp"
#include "../VehicleEVEnergy.hpp"
#include <algorithm>
#include <limits>
#include <memory>

using namespace charging_test;

namespace
{
    void checkExternal(Checks& check)
    {
        using namespace ev_external;
        using Status = Plan::Status;
        constexpr double k = joulesPerKWh;
        FastPorts real;
        real.fill();
        const auto queue = real.station.waitingVehicles();
        const double battery = real.first.batteryRemain();
        const ev_energy::RouteBudget exit{10*k, 50*k, 2.5*k};
        Profile p;
        p.station = "A";
        p.powerKW = 60;
        p.pricePerKWh = 30;
        p.terminalTargetJ = 5*k;
        p.waitSeconds = 30;
        p.dwellSeconds = 600;
        p.before = {{10000, 600, 7*k}};
        p.after = {{2000, 100, k}};
        const auto plan = evaluate(p, exit);
        check.expect(plan.feasible(), "7 kWh to station");
        check.near(plan.arrivalJ, 3*k, "arrival without borrowing charge");
        check.near(plan.chargeJ, 3*k, "minimum charge");
        check.near(plan.finalJ, 5*k, "common terminal target");
        check.near(plan.shortfallJ, 0, "no terminal shortfall after charging");
        check.near(plan.costYen, 90, "energy bill without time cost");
        check.near(plan.distanceM, 12000, "external metres only");
        check.near(plan.travelSeconds + plan.serviceSeconds + plan.waitSeconds, 910, "external seconds");
        ev_energy::ChargingCurve slow;
        slow.add(0, 15);
        check.expect(evaluate(p, exit, &slow).status == Status::InsufficientDwell,
                     "outside station cannot finish at vehicle limit");
        p.before.front().demandJ = 7.5*k;
        check.expect(evaluate(p, exit).feasible(), "exactly at reserve");
        p.before.front().demandJ = 8*k;
        check.expect(evaluate(p, exit).status == Status::StationUnreachable, "8 kWh needs a top-up");
        check.expect(evaluate(p, {12*k, 50*k, 2.5*k}).feasible(), "2 kWh acquired inside");
        p.before.push_back({10, 10, -2*k});
        check.expect(evaluate(p, exit).status == Status::StationUnreachable, "no future recovery credit");
        p.before = {{10000, 600, 7*k}};
        p.after = {{2000, 100, 4*k}, {100, 10, -3*k}};
        check.near(evaluate(p, exit).chargeJ, 3.5*k, "protect reserve before later recovery");
        p.after = {{2000, 100, 51*k}};
        check.expect(evaluate(p, exit).status == Status::Capacity, "unreachable beyond charging");
        p.after = {{2000, 100, 0.25*k}};
        p.dwellSeconds = 1;
        check.expect(evaluate(p, exit).status == Status::InsufficientDwell, "dwell includes waiting");
        p.station.clear();
        const auto skip = evaluate(p, exit);
        check.expect(skip.feasible() && skip.station.empty(), "no-charge alternative");
        check.near(skip.shortfallJ, 2.25*k, "terminal shortfall without charging");
        check.near(skip.costYen, 0, "no virtual charge bill");
        p.after.front().demandJ = k;
        check.expect(evaluate(p, exit).status == Status::EndpointUnreachable, "infeasible skip");
        check.expect(real.station.waitingVehicles() == queue && real.first.chargingVisits().size() == 1,
                     "no internal admissions or changes to the station queue");
        check.near(real.first.batteryRemain(), battery, "no internal battery transfer");
        check.near(real.station.instantaneousCharge(), 0, "no internal charging load");
        check.near(real.station.integratedCharge(), 0, "no internal charging energy");
    }

    void checkWork(Checks& check)
    {
        VehicleEVBodyProperty body;
        body.setEVspec(1500, 50 * joulesPerKWh, 2.2, 0.3, 0.01, 0.9, 8);
        const auto step = [&](double accel, double grade, double unitMs) {
            return ev_energy::wheelWork(body, 0.01, accel, grade, unitMs);
        };
        const auto flat = step(1e-6, 0, 100);
        check.near(flat.rollingJ, 147.09975, "rolling over 1 m");
        check.near(flat.dragJ, 39.765, "drag at 10 m/s");
        check.near(flat.gradeJ, 0, "flat road");
        check.near(flat.inertiaJ, 1800, "acceleration at 1 m/s²");
        check.near(step(-1e-6, 0, 100).inertiaJ, -1800, "braking");
        check.near(ev_energy::cruiseDemandJ(body, 0.01, 0, 100, 2000),
                   (147.09975 + 39.765) / 0.9 + 200, "cruise with auxiliary load");
        check.near(ev_energy::cruiseDemandJ(body, 0.01, -10, 100, 2000),
                   200, "no downhill credit at zero acceleration");
        check.near(ev_energy::wheelWork(body, 0, 1e-6, 10, 100).totalJ(), 0,
                   "no displacement");
        // Start at rest. Cover 50 m at 1 m/s², then 50 m at 10 m/s.
        body.setMaxAcceleration(1e-6);
        const auto launch = ev_energy::firstSection(body, 0, .01, 100, 0, 1200, .7);
        check.near(launch.durationMs, 15000, "accelerate then cruise");
        check.near(launch.exitSpeed, .01, "reach cruise speed");
        check.near(launch.demandJ, (147.09975 * 100 + 39.765 * 75 + 90000) / .9 + 18000,
                   "rolling, drag, rotation and auxiliaries");
        const auto shortLeg = ev_energy::firstSection(body, .003, .01, 8, 0, 0, .7);
        check.near(shortLeg.exitSpeed, .005, "short section from 3 to 5 m/s");
        check.near(shortLeg.durationMs, 2000, "no room to cruise");
        check.near(shortLeg.demandJ, (147.09975 * 8 + 39.765 * .17 * 8 + 14400) / .9,
                   "use only the attainable speed change");
        for (double speed : {.01, .015})
        {
            const auto steady = ev_energy::firstSection(body, speed, .01, 1, 0, 2000, .7);
            check.near(steady.demandJ, ev_energy::cruiseDemandJ(body, .01, 0, 100, 2000, .7),
                       "no acceleration or invented recovery");
        }
        check.near(ev_energy::firstSection(body, 0, .01, 0, 0, 1200, .7).demandJ, 0,
                   "nothing left in this section");
        const auto observed = ev_energy::firstSection(body, 0, .02, 100, 0, 0, .7, 15000);
        check.near(observed.durationMs, 15000, "observations already include acceleration");
        check.near(observed.exitSpeed, .01, "fit cruise speed to observed duration");
        check.near(ev_energy::firstSection(body, 0, .01, 100, 0, 0, .7, 10000).durationMs,
                   15000, "observed time cannot override acceleration and speed limits");
        auto map = std::make_shared<ev_energy::Drivetrain>();
        check.expect(map->regen.add(0, 0, 0, .8) && map->regen.prepare(), "downhill recovery");
        body.setDrivetrain(map);
        const auto hill = ev_energy::firstSection(body, 0, .01, 100, -10, 0, .7);
        ev_energy::RouteBudget low {20000, 100000, 10000};
        check.expect(hill.demandJ < 0 && !hill.consume(low), "no advance credit for descent");
        body.setDrivetrain(nullptr);
        for (int unit : {100, 200})
        {
            for (int grade : {-10, 0, 10})
            {
                const double slope = grade / 100.0;
                // 100 m at 10 m/s. Resolve gravity using rise/run independently.
                const double expected = 100 * (39.765 + 1500 * 9.80665
                    * (0.01 + slope) / std::sqrt(1 + slope * slope));
                double work = 0;
                for (int t = 0; t < 10000; t += unit)
                {
                    work += step(0, grade, unit).totalJ();
                }
                check.near(work, expected, "constant-speed work over 100 m");
            }
        }
    }

    void checkRouteBudget(Checks& check)
    {
        // kWh converted to J. A later descent cannot rescue a failed climb.
        const double k = joulesPerKWh;
        ev_energy::RouteBudget climb {4 * k, 6 * k, 0};
        check.expect(!climb.consume(5 * k), "climb before descent");
        check.expect(!climb.consume(-3 * k), "no recovery after depletion");

        ev_energy::RouteBudget reserve {4 * k, 6 * k, k};
        check.expect(reserve.consume(3 * k), "exactly at positive reserve");
        check.expect(reserve.consume(-7 * k), "descent before climb");
        check.near(reserve.remainingJ, 6 * k, "recovery bounded by capacity");
        check.expect(!reserve.consume(5 * k + 1), "one joule below reserve");
        ev_energy::RouteBudget empty {k, 2 * k, 0};
        check.expect(!empty.consume(k), "zero cannot power the next driving step");
        ev_energy::RouteBudget missing {k, 2 * k, 0};
        check.expect(!missing.consume(std::numeric_limits<double>::quiet_NaN()),
                     "unknown demand is not zero");

        // Actual delivery decides whether a 12 kWh leg preserves a 3 kWh reserve.
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        auto& gv = AppMates::getGVManager();
        const double saved = gv.getNumeric("EV_ROUTING_RESERVE_SOC");
        gv.resetNumeric("EV_ROUTING_RESERVE_SOC", 0.1);
        const std::vector<const Intersection*> gates {&station};
        for (int received : {5, 4})
        {
            EV car;
            car.prepare(station, 30, 10);
            car.addBatteryRemain(received * k);
            auto state = EVRouteForecast(car, nullptr, gates).initial();
            check.near(state.budget.reserveJ, 3 * k, "departure reserve");
            check.expect(state.budget.consume(12 * k) == (received == 5),
                         "use delivered energy at departure");
        }
        gv.resetNumeric("EV_ROUTING_RESERVE_SOC", saved);
    }

    using Labels = ev_energy::RouteLabels<int>;

    void checkMergedRoutes(Checks& check)
    {
        // Both branches enter the same directed section 2 before station 3.
        // A arrives in 5 min, B in 7 min. The final leg costs 2 kWh.
        const double k = joulesPerKWh;
        struct Case { double aKWh, bKWh, bCost; };
        const Case cases[] = {{1, 3, 7}, {1, 3, 5}, {1, 2.4, 7}, {2.5, 3, 5}};
        for (const auto& test : cases)
        {
            const double energy[] = {test.aKWh, test.bKWh};
            const double cost[] = {5, test.bCost};
            // Independent h=0 reference: enumerate both complete paths in kWh.
            double best = std::numeric_limits<double>::infinity();
            for (int i : {0, 1})
            {
                if (energy[i] - 2 >= 0.5)
                {
                    best = std::min(best, cost[i] + 1);
                }
            }
            for (int first : {0, 1})
            {
                Labels labels;
                for (int i : {first, 1 - first})
                {
                    const EVRouteForecast::State start {{4 * k, 4 * k, 0.5 * k}, 0, 0.01, 1, false};
                    labels.offer({i, start, 0, 0, 0, Labels::none()}, 0);
                }
                auto goal = Labels::none();
                for (auto id = labels.pop(); id != Labels::none(); id = labels.pop())
                {
                    const auto step = labels[id];
                    if (step.node == 3)
                    {
                        goal = id;
                        break;
                    }
                    auto next = step;
                    next.parent = id;
                    if (step.node == 2)
                    {
                        if (!next.state.budget.consume(2 * k))
                        {
                            continue;
                        }
                        next.node = 3;
                        next.cost += 1;
                    }
                    else
                    {
                        next.node = 2;
                        next.state.timeMs = (step.node == 0 ? 5 : 7) * 60000;
                        next.state.budget.remainingJ = energy[step.node] * k;
                        next.cost = cost[step.node];
                    }
                    labels.offer(next, next.cost);
                }
                check.expect((goal != Labels::none()) == std::isfinite(best), "merge feasibility");
                if (goal != Labels::none())
                {
                    const auto& end = labels[goal];
                    const auto& merge = labels[end.parent];
                    const int branch = labels[merge.parent].node;
                    check.expect(merge.node == 2 && (branch == 0 || branch == 1), "merge path");
                    check.near(end.cost, best, "merge reference cost");
                    check.expect(end.state.budget.remainingJ >= 0.5 * k, "merge reserve");
                    if (test.aKWh == 1)
                    {
                        check.expect(branch == 1, "reconstruct B in either discovery order");
                        check.near(end.state.budget.remainingJ, k, "B arrives with 1 kWh");
                    }
                }
            }
        }
    }

    void checkArrivalQueue(Checks& check)
    {
        Labels labels;
        Labels::Arrival a {2, {{3, 4, 0.5}, 300000, 0.01, 1, false}, 8, 0, 0, Labels::none()};
        labels.offer(a, a.cost);
        a.cost = 5;
        const auto better = labels.offer(a, a.cost);
        check.expect(better != Labels::none() && labels.pop() == better
                     && labels.pop() == Labels::none(), "skip superseded arrival");
        Labels distinct;
        Labels::Arrival variants[] = {a, a, a, a, a, a};
        variants[1].state.timeMs += 100;
        variants[2].state.speed *= 2;
        ++variants[3].state.nextGate;
        variants[4].state.servedHere = true;
        variants[5].state.budget.remainingJ += 1;
        for (const auto& b : variants) distinct.offer(b, b.cost);
        int count = 0;
        while (distinct.pop() != Labels::none()) ++count;
        check.expect(count == 6, "distinct forecast states survive");

        // Equal forecasts do not imply equal possible continuations. Only the
        // second path can use approach 10 again without cycling in this leg.
        Labels histories;
        auto parent = a;
        parent.state.timeMs -= 100;
        parent.node = 10;
        auto left = a;
        left.parent = histories.offer(parent, 1);
        parent.node = 11;
        auto right = a;
        right.cost += 1;
        right.parent = histories.offer(parent, 1);
        const auto viaLeft = histories.offer(left, left.cost);
        const auto viaRight = histories.offer(right, right.cost);
        check.expect(viaLeft != Labels::none() && viaRight != Labels::none(),
                     "retain incomparable histories");
        auto back = a;
        back.node = 10;
        back.state.timeMs += 100;
        back.parent = viaLeft;
        check.expect(histories.offer(back, 7) == Labels::none(), "left would revisit 10");
        back.parent = viaRight;
        check.expect(histories.offer(back, 8) != Labels::none(), "right can still reach 10");

        auto revisit = a;
        revisit.parent = better;
        revisit.state.timeMs += 100;
        check.expect(labels.offer(revisit, 6) == Labels::none(), "no cycle inside a leg");
        ++revisit.state.nextGate;
        check.expect(labels.offer(revisit, 6) != Labels::none(), "revisit after a waypoint");
        Labels limited(1);
        limited.offer(a, a.cost);
        ++a.node;
        check.expect(limited.offer(a, a.cost) == Labels::none() && limited.truncated(),
                     "a storage limit leaves reachability unresolved");
        VehicleEV::ChargingRouteTrial failure;
        failure.status = VehicleEV::ChargingRouteTrial::Status::BatteryInfeasible;
        failure.alternatives = VehicleEV::ChargingRouteTrial::Alternatives::Incomplete;
        check.expect(std::string(failure.reason()) == "search_incomplete",
                     "report an incomplete search separately from a shortfall");
    }

    void checkUsableCapacity(Checks& check)
    {
        constexpr double k = joulesPerKWh;
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        EV car;
        car.prepare(station, 60, 43.2, 54);
        const auto& body = *static_cast<const VehicleEVBodyProperty*>(car.body());
        check.near(body.nominalBatteryCapacityWs(), 60 * k, "nominal energy");
        check.near(body.batteryCapacityWs(), 54 * k, "usable window");
        check.near(car.SOC(), 0.8, "usable SoC");
        check.near(body.energyAtSOC(0.1), 5.4 * k, "usable reserve");
        const auto regen = car.addBatteryRemain(11 * k);
        check.near(regen.deltaJ, 10.8 * k, "usable headroom");
        check.near(regen.rejectedJ, 0.2 * k, "regeneration beyond usable window");
        check.near(car.SOC(), 1, "full usable window");
        const auto draw = car.addBatteryRemain(-55 * k);
        check.near(draw.unmetJ, k, "nominal buffer is inaccessible");
        check.near(car.SOC(), 0, "empty usable window");

        auto& clock = AppMates::getTimeManager();
        const auto original = clock.unit();
        for (int ms : {100, 200})
        {
            clock.setUnit(ms);
            car.prepare(station, 60, 10.8, 54);
            car.setChargingInCS(true);
            const double predicted = station.chargingTimeForRouting(&car);
            check.near(predicted, 1944, "forecast 20-80% at 60 kW");
            int elapsed = 0;
            bool done = false;
            while (!done && elapsed < 1945000)
            {
                done = station.applyChargingStep(&car);
                elapsed += ms;
            }
            check.expect(done && std::abs(elapsed - predicted * 1000) <= ms,
                         "usable charge duration within one step");
            check.near(car.batteryRemain() - 10.8 * k, 32.4 * k, "usable charge gain");
            check.near(car.SOC(), 0.8, "usable charging target");
        }
        clock.setUnit(original);
    }

    void checkAcceptance(Checks& check)
    {
        using namespace charging_quantity;
        struct Customer : EV
        {
            void start(CSNodeBase& station, double arrivalKWh,
                       const std::shared_ptr<ev_energy::ChargingCurve>& curve)
            {
                prepare(station, 60, arrivalKWh, 50);
                static_cast<VehicleEVBodyProperty*>(_body.get())->setChargingCurve(curve);
            }
            void request(CSNodeFast& station, const Plan& plan)
            {
                setTargetCS(&station);
                _quantity = plan;
                station.addEV(this);
            }
        };
        auto curve = std::make_shared<ev_energy::ChargingCurve>();
        check.expect(curve->add(0, 60) && curve->add(.6, 30), "synthetic acceptance curve");
        CSNodeFast station("000020", "1111", nullptr);
        configure(station, 1, 60);
        auto& clock = AppMates::getTimeManager();
        const auto original = clock.unit();
        for (int ms : {100, 7000, 850000})
        {
            clock.setUnit(ms);
            for (int arrival : {10, 30})
            {
                Customer car;
                car.start(station, arrival, curve);
                station.addEV(&car);
                const double forecast = station.chargingTimeForRouting(&car);
                check.near(forecast, arrival == 10 ? 2400 : 1200, "40 or 20 minutes");
                station.renewEstimatedWaitingTime();
                check.near(station.estimatedWaitingTime(), forecast, "release time");
                int elapsed = 0;
                bool complete = false;
                while (!complete && elapsed < 2400000)
                {
                    complete = station.applyChargingStep(&car);
                    elapsed += ms;
                }
                check.expect(complete && elapsed >= 1000 * forecast
                             && elapsed < 1000 * forecast + ms, "tick-rounded completion");
                check.near(car.batteryRemain(), 40 * kWh, "stop at 80% usable");
                station.removeEV(&car);
            }
        }
        Customer car;
        car.start(station, 10, curve);
        const auto& body = *static_cast<const VehicleEVBodyProperty*>(car.body());
        check.near(body.chargingPowerKW(30 * kWh - 1, 90), 60, "lower band");
        check.near(body.chargingPowerKW(30 * kWh, 90), 30, "inclusive breakpoint");
        check.near(body.nextChargingBoundaryJ(0), 30 * kWh, "next breakpoint");
        check.near(body.nextChargingBoundaryJ(30 * kWh), 50 * kWh, "last band");
        check.near(body.chargingDurationSeconds(25*kWh, 35*kWh, 60), 900,
                   "use predicted arrival instead of current energy");
        car.setChargingInCS(true);
        station.setOutPower(0);
        check.expect(std::isinf(station.chargingTimeForRouting(&car)), "zero-power forecast");
        check.expect(!station.applyChargingStep(&car), "no charge without power");
        check.near(car.batteryRemain(), 10 * kWh, "zero-power energy");
        station.setOutPower(60);

        clock.setUnit(1500000);
        for (double target : {.6, .7})
        {
            Policy policy {40, 80, target, target, 0, 0, 0};
            const auto plans = proposals(policy, 50*kWh, 25*kWh, 0, 60, 1, {}, curve.get());
            check.expect(plans.size() == 1, "partial quantity");
            if (plans.empty()) continue;
            const auto plan = choose(plans, 0, [](const Plan&){ return true; });
            Customer partial;
            partial.start(station, 25, curve);
            partial.request(station, plan);
            check.near(plan.serviceSeconds, target == .6 ? 300 : 900, "partial duration");
            check.near(station.chargingTimeForRouting(&partial), plan.serviceSeconds,
                       "partial release forecast");
            check.expect(station.applyChargingStep(&partial), "cross boundary and target");
            check.near(partial.batteryRemain(), target * 50 * kWh, "precise request");
            const auto& actual = partial.chargingVisits().back().quantity;
            check.near(actual.seconds, plan.serviceSeconds, "active time within last tick");
            check.near(actual.billedKWh, plan.requestJ / kWh, "no billing unused power");
            station.removeEV(&partial);
        }
        Policy policy {40, 80, .8, .8, 600, 0, 0};
        auto choices = proposals(policy, 50*kWh, 25*kWh, 0, 60, 1, {}, curve.get());
        check.expect(!choices.empty(), "time-limited request");
        if (!choices.empty())
        {
            check.near(choices.back().requestJ / kWh, 7.5, "time cap across breakpoint");
            auto plan = choose(choices, 0, [](const Plan&){ return true; });
            Customer delayed;
            delayed.start(station, 24, curve);
            delayed.request(station, plan);
            check.expect(station.applyChargingStep(&delayed), "time limit at actual arrival");
            const auto& actual = delayed.chargingVisits().back().quantity;
            check.near(actual.seconds, 600, "actual time cap");
            check.near(actual.acceptedJ / kWh, 8, "arrival mismatch");
            check.expect(std::string(actual.reason) == "time_limit", "release reason");
            station.removeEV(&delayed);
        }
        CSNodeNormal normal("000003", "11", nullptr);
        configure(normal, 1, 80);
        normal.setChargingConversion(CSNodeBase::PowerBasis::AC, .8);
        normal.setOutPower(50);
        Customer ac;
        ac.start(normal, 25, curve);
        ac.setChargingInCS(true);
        clock.setUnit(570000);
        check.near(normal.chargingTimeForRouting(&ac), 1650, "40 kW then 30 kW");
        check.expect(!normal.applyChargingStep(&ac), "cross one breakpoint");
        check.near(ac.batteryRemain(), 31 * kWh, "450 s plus 120 s");
        check.near(ac.lastChargingEnergy().inputJ, 7.5 * kWh, "AC conversion once");
        check.near(normal.chargingTimeForRouting(&ac), 1080, "remaining time at 30 kW");
        clock.setUnit(original);
    }


    void checkBounds(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        EV car;
        const VehicleEV& observer = car;
        car.prepare(station, 50, 49);
        const auto gain = car.addBatteryRemain(2 * joulesPerKWh);
        check.near(car.batteryRemain(), 50 * joulesPerKWh, "clip before reading SoC");
        check.near(gain.deltaJ, joulesPerKWh, "accepted");
        check.near(gain.rejectedJ, joulesPerKWh, "excess");
        check.near(gain.unmetJ, 0, "no deficit");
        for (int i = 0; i < 3; ++i)
        {
            check.near(observer.SOC(), 1, "full");
            check.near(station.chargingTimeForRouting(&car), 0, "no charge required");
            check.near(observer.batteryRemain(), 50 * joulesPerKWh, "stable after reads");
        }
        car.prepare(station, 50, 1);
        const auto draw = car.addBatteryRemain(-2 * joulesPerKWh);
        check.near(car.batteryRemain(), 0, "depleted before reading SoC");
        check.near(draw.deltaJ, -joulesPerKWh, "discharged");
        check.near(draw.unmetJ, joulesPerKWh, "unmet demand");
        check.near(draw.rejectedJ, 0, "no excess");
        check.near(observer.SOC(), 0, "empty");
        check.near(observer.batteryRemain(), 0, "still depleted");
        check.near(observer.lastBatteryChange().unmetJ, joulesPerKWh, "deficit after reads");

        // A nearly full battery is already above the station target.
        car.addBatteryRemain(50 * joulesPerKWh - 100);
        car.setChargingInCS(true);
        check.expect(station.applyChargingStep(&car), "already complete");
        check.near(car.chargingValue(), 0, "no charging above target");
        check.near(car.lastChargingEnergy().inputJ, 0, "no input above target");
        check.near(station.instantaneousCharge(), 0, "station excludes unused power");
        const auto top = car.addBatteryRemain(6000);
        check.near(top.deltaJ, 100, "last 100 J of physical headroom");
        check.near(top.rejectedJ, 5900, "physical overflow");
        check.near(observer.SOC(), 1, "saturated");
    }

    void checkChargingConversion(Checks& check, CSNodeBase& station)
    {
        using Basis = CSNodeBase::PowerBasis;
        configure(station, 1, 10);
        EV car;
        car.prepare(station, 50, 39);
        car.setChargingInCS(true);
        auto& clock = AppMates::getTimeManager();
        const auto original = clock.unit();
        clock.setUnit(1000);
        const auto step = [&](double inputJ, double batteryJ, bool complete) {
            station.initCharge();
            const double before = car.batteryRemain();
            const bool done = station.applyChargingStep(&car);
            check.expect(done == complete, "target status");
            const auto& energy = car.lastChargingEnergy();
            check.near(energy.inputJ, inputJ, "AC input");
            check.near(energy.batteryJ, batteryJ, "accepted energy");
            check.near(energy.lossJ, inputJ - batteryJ, "conversion loss");
            check.near(energy.inputWh(), inputJ / 3600, "input Wh");
            check.near(energy.batteryWh(), batteryJ / 3600, "battery Wh");
            check.near(energy.lossWh(), (inputJ - batteryJ) / 3600, "loss Wh");
            check.near(car.batteryRemain() - before, batteryJ, "actual gain");
            check.near(car.chargingValue(), batteryJ, "EV battery record");
            check.near(station.instantaneousCharge(), batteryJ, "station battery record");
            return done;
        };
        step(10000, 10000, false); // Legacy default.
        check.expect(station.setChargingConversion(Basis::Battery, 0.9), "battery basis");
        step(10000 / 0.9, 10000, false);
        check.expect(station.setChargingConversion(Basis::AC, 1), "unit efficiency");
        step(10000, 10000, false);
        check.expect(station.setChargingConversion(Basis::AC, 0.9), "AC basis");
        for (double invalid : {-0.1, 0.0, 1.01, std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN()})
        {
            check.expect(!station.setChargingConversion(Basis::Battery, invalid),
                         "reject invalid efficiency");
            check.near(station.batteryPowerKW(), 9, "retain valid conversion");
        }
        station.setOutPower(0);
        check.expect(std::isinf(station.chargingTimeForRouting(&car)), "zero power forecast");
        step(0, 0, false);
        station.setOutPower(10);
        for (int ms : {1000, 200})
        {
            clock.setUnit(ms);
            car.addBatteryRemain(40 * joulesPerKWh - 13500 - car.batteryRemain());
            const double predicted = station.chargingTimeForRouting(&car);
            check.near(predicted, 1.5, "13.5 kJ at 9 kW");
            int elapsed = 0;
            bool done = false;
            while (!done && elapsed < 1500)
            {
                // Only the last partial step draws less than 10 kW times the unit.
                const int activeMs = std::min(ms, 1500 - elapsed);
                elapsed += ms;
                done = step(10 * activeMs, 9 * activeMs, elapsed >= 1500);
            }
            check.expect(done && std::abs(elapsed - predicted * 1000) <= ms,
                         "forecast within one step");
            check.near(car.batteryRemain(), 40 * joulesPerKWh, "exact target");
            step(0, 0, true);
        }
        clock.setUnit(original);
    }

    struct DrivingEV : EV
    {
        VehicleEVBodyProperty& properties()
        {
            return *static_cast<VehicleEVBodyProperty*>(_body.get());
        }

        void place(const Section& road, ulint entry, double metres)
        {
            _location.setIntersection(nullptr);
            _location.setSection(&road);
            _location.setSectionInflowTime(entry);
            _location.setDistanceFromInflowBorder(metres);
            motion(0, 0);
        }

        void motion(double speedMps, double accelMps2)
        {
            _behavior.setVelocity(speedMps / 1000.0);
            _behavior.setAccel(accelMps2 / 1e6);
        }
    };

    // 微速の観測時間を残距離で按分し、補機負荷を一度だけ見込む。
    // Prorate the observed time over the remaining link and count auxiliaries once.
    void checkCreepingRoute(Checks& check, bool observed, double moved)
    {
        using Point = amu::geometry::AmuPoint;
        using Status = EVRouteForecast::Status;
        auto& clock = AppMates::getTimeManager();
        auto& gv = AppMates::getGVManager();
        const auto start = clock.time();
        const bool savedEnergy = gv.getFlag("FLAG_USE_EV_LINK_ENERGY");
        const bool savedAcceleration = gv.getFlag("FLAG_FORECAST_EV_ACCELERATION");
        gv.resetFlag("FLAG_USE_EV_LINK_ENERGY", observed);

        CSNodeFast a("000001", "11", nullptr);
        configure(a, 1, 60);
        CSNodeFast b("000002", "11", nullptr);
        configure(b, 1, 60);
        a.setCenter(Point(0, 0, 0));
        b.setCenter(Point(100, 0, 0));
        a.setNext(&b);
        b.setNext(&a);
        Connector from(0, a.center()), to(1, b.center());
        Section road("000001000002", &a, &b, nullptr);
        a.setNextSection(0, &road);
        b.setNextSection(0, &road);
        road.addVertex(Point(0, -3, 0));
        road.addVertex(Point(0, 3, 0));
        road.addVertex(Point(100, 3, 0));
        road.addVertex(Point(100, -3, 0));
        road.calcLength();
        auto* lane = new LaneInSection("00000101", &from, &to,
            new amu::geometry::AmuLineSegment(from.point(), to.point()), &road);
        road.addLane(lane);
        road.setSpeedLimit(true, 36);
        auto& flow = *b.linkFlowRecord(0);
        flow.setDirection(0);
        flow.setSection(&road);
        road.setLinkFlowRecord(true, &flow);
        flow.recordPositionsInSection();

        DrivingEV car;
        car.prepare(a, 60, 9.34);
        car.properties().setMaxAcceleration(1e-6);
        car.place(road, start, moved);
        lane->agents().push_back(&car);
        clock.setTime(start + 120000);
        flow.calcMacroQuantities();
        check.near(flow.estimatedTravelTimeInSection(), 130000, "120 s queue plus 10 s free flow");

        const std::vector<const Intersection*> gates {&b};
        const double ms = 130000 * (100 - moved) / 100;
        for (bool accelerate : {false, true})
        {
            gv.resetFlag("FLAG_FORECAST_EV_ACCELERATION", accelerate);
            car.setAccessoryPowerW(0);
            const EVRouteForecast route(car, nullptr, gates);
            const Section* failed = nullptr;
            auto traction = route.initial();
            check.expect(route.advance(traction, nullptr, &a, &b, failed) == Status::Valid,
                         "traction only at very low speed");
            car.setAccessoryPowerW(2000);
            auto loaded = route.initial();
            check.expect(route.advance(loaded, nullptr, &a, &b, failed) == Status::Valid,
                         "creeping queue reachable with 2 kW auxiliaries");
            check.near(loaded.timeMs - clock.time(), ms, "forecast remaining time [ms]");
            check.near(traction.budget.remainingJ - loaded.budget.remainingJ, 2 * ms,
                       "auxiliary demand for remaining time [J]");
            auto low = route.initial();
            low.budget.remainingJ = 0.01 * joulesPerKWh;
            check.expect(route.advance(low, nullptr, &a, &b, failed) == Status::BatteryInfeasible
                         && failed == &road, "insufficient battery still rejected");
        }
        auto curve = std::make_shared<ev_energy::ChargingCurve>();
        curve->add(0, 60);
        curve->add(.6, 30);
        car.properties().setChargingCurve(curve);
        const EVRouteForecast approach(car, &b, gates);
        VehicleEV::ChargingRouteTrial::Visit visit;
        auto state = approach.initial();
        const Section* failure = nullptr;
        check.expect(approach.advance(state, nullptr, &a, &b, failure, &visit) == Status::Valid
                     && visit.arrivalJ < car.batteryRemain(), "arrival includes link demand");
        check.near(visit.serviceSeconds, (36 * joulesPerKWh - visit.arrivalJ) / 60000 + 1440,
                   "terminal service starts at predicted arrival SoC");
        const auto delivery = car.properties().chargeForSeconds(
            visit.arrivalJ, visit.departureJ, 60, visit.serviceSeconds);
        check.near(visit.arrivalJ + delivery.joules, 48 * joulesPerKWh, "restore target");
        lane->clearAgents();
        clock.setTime(start);
        gv.resetFlag("FLAG_USE_EV_LINK_ENERGY", savedEnergy);
        gv.resetFlag("FLAG_FORECAST_EV_ACCELERATION", savedAcceleration);
    }

    void checkDrivetrain(Checks& check)
    {
        // EV bodies are destroyed through a VehicleBodyProperty pointer.
        std::weak_ptr<const ev_energy::Drivetrain> observer;
        {
            DrivingEV temporary;
            auto model = std::make_shared<ev_energy::Drivetrain>();
            observer = model;
            temporary.properties().setDrivetrain(model);
            model.reset();
            check.expect(!observer.expired(), "vehicle retains the shared table");
        }
        check.expect(observer.expired(), "destroyed vehicle releases the shared table");

        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        DrivingEV car;
        car.prepare(station, 60, 25, 50);
        auto& body = car.properties();
        auto& clock = AppMates::getTimeManager();
        const auto original = clock.unit();
        clock.setUnit(100);
        const auto setEnergy = [&](double joules) {
            car.addBatteryRemain(joules - car.batteryRemain());
        };

        // #53: near-steady and steady descent with the legacy recovery curve.
        const auto descend = [&](double accel) {
            car.motion(10, accel);
            const auto work = ev_energy::wheelWork(body, 0.01, accel * 1e-6, -10, 100);
            check.expect(work.totalJ() < 0, "negative downhill work");
            return car.applyDrivingEnergy(work.totalJ()).deltaJ;
        };
        check.near(descend(0), -200, "legacy steady descent");
        check.near(descend(-1e-5), -200, "legacy recovery at very light braking");
        auto drive = std::make_shared<ev_energy::Drivetrain>();
        check.expect(drive->drive.add(0, 0, 0, 0.8) && drive->drive.prepare(), "drive table");
        body.setDrivetrain(drive);
        car.motion(10, -1);
        check.near(car.applyDrivingEnergy(-1000).deltaJ, 1000 * std::exp(-0.0411) - 200,
                   "drive-only table retains braking curve");
        car.motion(10, 0);
        const double flat = ev_energy::wheelWork(body, 0.01, 0, 0, 100).totalJ();
        const double forecast = ev_energy::cruiseDemandJ(body, 0.01, 0, 100, 2000, car.SOC());
        check.near(car.applyDrivingEnergy(flat).deltaJ, -forecast, "drive forecast");
        check.near(car.lastDrivingEnergy().propulsionJ, flat / 0.8, "mapped propulsion");

        // Synthetic 2x2x2 grid with an interaction term to test trilinear interpolation.
        auto regen = std::make_shared<ev_energy::Drivetrain>();
        for (int v : {0, 1})
        for (int p : {0, 1})
        for (int s : {0, 1})
        {
            const double value = 0.4 + 0.08 * v + 0.16 * p + 0.12 * s + 0.08 * v * p * s;
            check.expect(regen->regen.add(18 + 36 * v, 4 + 8 * p, 0.2 + 0.6 * s, value),
                         "recovery point");
        }
        check.expect(regen->regen.prepare(), "complete recovery table");
        body.setDrivetrain(regen);
        const auto brake = [&](double speedMps, double kW, double soc, double efficiency) {
            setEnergy(body.energyAtSOC(soc));
            car.motion(speedMps, -1);
            const double work = -kW * 100;
            const auto change = car.applyDrivingEnergy(work);
            const auto e = car.lastDrivingEnergy();
            check.near(e.wheelJ, work, "signed wheel work");
            check.near(e.convertedJ, -work * efficiency, "recovery interpolation");
            check.near(e.recoveredJ, e.convertedJ, "no limit by default");
            check.near(change.deltaJ, e.convertedJ - 200, "net battery change");
        };
        brake(5, 4, 0.2, 0.4);
        brake(15, 12, 0.8, 0.84);
        brake(7.5, 10, 0.35, 0.57375);
        brake(20, 2, 0.9, 0.6);
        brake(1, 15, 0.1, 0.56);
        car.motion(0, -1);
        const double stopped = ev_energy::wheelWork(body, 0, -1e-6, -10, 100).totalJ();
        check.near(car.applyDrivingEnergy(stopped).deltaJ, -200, "no recovery at rest");
        car.motion(10, 0);
        check.near(car.applyDrivingEnergy(90).deltaJ, -300, "fallback drive efficiency");
        check.expect(descend(-1e-5) > 0, "mapped recovery under light braking");
        const double downhill = ev_energy::cruiseDemandJ(body, 0.01, -10, 100, 2000, car.SOC());
        check.expect(downhill < 0, "mapped recovery at steady speed");
        check.near(descend(0), -downhill, "downhill forecast");

        auto limitOnly = std::make_shared<ev_energy::Drivetrain>();
        check.expect(limitOnly->limit.add(0, 0, 0, 0) && limitOnly->limit.prepare(),
                     "zero power disables recovery");
        body.setDrivetrain(limitOnly);
        car.motion(10, -1);
        check.near(car.applyDrivingEnergy(-1000).deltaJ, -200, "only auxiliaries draw power");
        check.near(car.lastDrivingEnergy().limitedJ(), 1000 * std::exp(-0.0411),
                   "limit-only table retains legacy coefficient");

        auto capped = std::make_shared<ev_energy::Drivetrain>();
        check.expect(capped->regen.add(0, 0, 0, 0.6) && capped->regen.prepare(), "fixed recovery");
        check.expect(capped->limit.add(0, 0, 0, 3) && capped->limit.prepare(), "3 kW limit");
        body.setDrivetrain(capped);
        car.motion(10, -1);
        for (int ms : {100, 200})
        {
            clock.setUnit(ms);
            setEnergy(body.batteryCapacityWs() - 50);
            const auto full = car.applyDrivingEnergy(-10 * ms);
            const auto e = car.lastDrivingEnergy();
            check.near(e.convertedJ, 6 * ms, "before power cap");
            check.near(e.recoveredJ, 3 * ms, "capped before auxiliaries");
            check.near(e.limitedJ(), 3 * ms, "power-limited recovery");
            check.near(e.auxiliaryJ, 2 * ms, "auxiliary demand");
            check.near(e.auxiliaryFromRegenJ(), 2 * ms, "direct auxiliary supply");
            check.near(full.deltaJ, 50, "remaining headroom");
            check.near(full.rejectedJ, ms - 50, "battery clipping after auxiliary offset");
            const auto clipped = car.stepEnergy();
            check.expect(clipped.hasRoadSample(), "braking is a road sample");
            check.near(clipped.batteryRegenJ(), 50, "only headroom reaches battery");
            check.near(clipped.acceptedRegenJ(), 2 * ms + 50, "auxiliaries and accepted gain");
            check.near(clipped.netRoadJ(), -50, "negative road use at upper bound");
            check.near(clipped.acceptedRegenJ() + clipped.change.rejectedJ,
                       e.recoveredJ, "separate charge clipping from power cap");
            setEnergy(50);
            check.expect(!car.stepEnergy().hasRoadSample(), "manual change is not driving");
            const auto low = car.applyDrivingEnergy(-ms);
            check.near(car.lastDrivingEnergy().auxiliaryFromRegenJ(), 0.6 * ms,
                       "partial auxiliary supply");
            check.near(low.unmetJ, 1.4 * ms - 50, "low battery after auxiliary offset");
            const auto depleted = car.stepEnergy();
            check.near(depleted.batteryRegenJ(), 0, "no battery gain below auxiliary load");
            check.near(depleted.netRoadJ(), 50, "only available energy spent");
            check.near(depleted.drive.auxiliaryJ - depleted.acceptedRegenJ()
                           - depleted.change.unmetJ, depleted.netRoadJ(), "unmet load excluded");
        }
        clock.setUnit(original);
    }

    void checkAuxiliaryLoads(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        for (double hvacW : {0.0, 800.0, 1800.0})
        {
            DrivingEV car;
            car.prepare(station, 50, 25);
            ev_energy::AuxiliaryPower load;
            load.baseW = 200;
            load.hvacW = hvacW;
            load.split = true;
            car.setAuxiliaryPower(load);
            const double expected = (200 + hvacW) * 10;
            for (double speed : {0.0, 10.0})
            {
                car.motion(speed, 0);
                const auto before = car.auxiliaryEnergy();
                const double start = car.batteryRemain();
                // Isolate auxiliaries with zero wheel work for 10 s at 100 ms.
                for (int i = 0; i < 100; ++i) car.applyDrivingEnergy(0);
                const auto& after = car.auxiliaryEnergy();
                check.near(start - car.batteryRemain(), expected, "10 s load");
                check.near(after.baseJ - before.baseJ, 2000, "base load");
                check.near(after.hvacJ - before.hvacJ, hvacW * 10, "HVAC");
                check.near(after.stoppedBaseJ + after.stoppedHvacJ, expected, "stopped subset");
            }
            car.setAccessoryPowerW(600);
            check.expect(!car.hasSplitAuxiliary(), "combined load replaces split");
            check.near(car.accessory(), 60, "no residual HVAC in combined mode");
        }
    }

    void checkDriving(Checks& check)
    {
        CSNodeFast station("000019", "1111", nullptr);
        configure(station, 1, 60);
        DrivingEV car;
        auto& clock = AppMates::getTimeManager();
        const auto original = clock.unit();
        const double rate = std::exp(-0.0411);
        for (int ms : {100, 200})
        {
            clock.setUnit(ms);
            car.prepare(station, 50, 25);
            car.motion(0, 0);
            check.near(car.regenerativeRate(), 0, "zero acceleration");
            check.near(car.accessory(), 2.0 * ms, "auxiliary joules per step");
            const double before = car.batteryRemain();
            for (int t = 0; t < 1000; t += ms)
            {
                car.applyDrivingEnergy(0);
            }
            check.near(before - car.batteryRemain(), 2000, "auxiliary joules per second");

            // Integrate the same piecewise-constant speed and acceleration samples.
            // Check components against #14's independent one-metre reference values.
            for (int sign : {1, -1})
            {
                car.motion(10, sign);
                const auto& body = *static_cast<const VehicleEVBodyProperty*>(car.body());
                const auto step = ev_energy::wheelWork(body, 0.01, sign * 1e-6, 0, ms);
                const double referenceJ = 147.09975 + 39.765 + sign * 1800;
                const double expected = sign > 0 ? -referenceJ / 0.9 : -referenceJ * rate;
                const double start = car.batteryRemain();
                for (int t = 0; t < 1000; t += ms)
                {
                    const auto change = car.applyDrivingEnergy(step.totalJ());
                    check.near(change.rejectedJ + change.unmetJ, 0, "unconstrained step");
                }
                check.near(car.batteryRemain() - start, expected * 10 - 2000,
                           "traction or regeneration minus accessories");
            }
            check.near(car.regenerativeRate(), rate, "braking at -1 m/s²");
            car.addBatteryRemain(50 * joulesPerKWh - 100 - car.batteryRemain());
            const auto full = car.applyDrivingEnergy(-1000);
            check.near(full.deltaJ, 100, "net recovery limited to headroom");
            check.near(full.rejectedJ, 1000 * rate - car.accessory() - 100,
                       "serve auxiliary load before rejecting excess");
            check.near(car.SOC(), 1, "full after braking");
            car.addBatteryRemain(50 - car.batteryRemain());
            const auto empty = car.applyDrivingEnergy(90);
            check.near(empty.deltaJ, -50, "discharge capped by available energy");
            check.near(empty.unmetJ, 100 + car.accessory() - 50, "unmet driving load");
        }
        clock.setUnit(original);
    }
}

int main()
{
    AppMates app(3600000);
    initialize(app);
    Checks check;
    checkWork(check);
    checkExternal(check);
    checkRouteBudget(check);
    checkMergedRoutes(check);
    checkArrivalQueue(check);
    checkBounds(check);
    checkAcceptance(check);
    checkUsableCapacity(check);
    CSNodeNormal normal("000003", "11", nullptr);
    CSNodeFast fast("000019", "1111", nullptr);
    checkChargingConversion(check, normal);
    checkChargingConversion(check, fast);
    checkDriving(check);
    checkDrivetrain(check);
    checkAuxiliaryLoads(check);
    for (bool observed : {false, true})
        for (double moved : {0., 0.15}) checkCreepingRoute(check, observed, moved);
    return check.failures != 0;
}

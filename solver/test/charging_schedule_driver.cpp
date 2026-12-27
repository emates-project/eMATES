// One physical approach, with the clock advanced independently of motion.
#include "../AppCalc.hpp"
#include "../CSNodeFast.hpp"
#include "../GVManager.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace
{
    using Schedule = ChargingDecisionSchedule;

    bool checkClock()
    {
        Schedule schedule;
        schedule.request(Schedule::Initial, 900);
        if (!schedule.take(900, 500).reasons) return false;
        schedule.request(Schedule::Information, 930);
        schedule.request(Schedule::Deferred, 1390);
        if (schedule.take(1399, 500).reasons) return false;
        const auto due = schedule.take(1400, 500);
        if (due.requested != 930 || due.reasons != (Schedule::Deferred | Schedule::Information)
            || schedule.take(1400, 0).reasons) return false;
        schedule.request(Schedule::Infeasible, 1410);
        if (schedule.take(1410, 500).reasons != Schedule::Infeasible) return false;
        // Staggered phases must be reproducible, distinct and free of random draws.
        auto first = [](const std::string& id) {
            Schedule timer;
            timer.request(Schedule::Initial, 0);
            timer.take(0, 0);
            timer.periodic(4000000, 1800000, true, id);
            return timer.take(4000000, 0).requested;
        };
        return first("000001") == first("000001") && first("000001") != first("000002")
            && first("000001") > 0 && first("000001") < 1800000;
    }

    class Driver : public AppCalc
    {
    public:
        bool run()
        {
            if (!_simulator->run(1200)) return false;
            const auto& fleet = getObjectManager().vehicles();
            if (fleet.size() != 1) return false;
            auto* ev = dynamic_cast<VehicleEV*>(fleet.front());
            if (!ev || !ev->location()->section()) return false;
            const auto* rear = ev->location()->prevIntersection();
            const auto* front = ev->location()->section()->anotherIntersection(rear);
            auto* first = dynamic_cast<CSNodeFast*>(_simulator->roadMap()->intersection("000100"));
            auto* second = dynamic_cast<CSNodeFast*>(_simulator->roadMap()->intersection("000101"));
            if (!first || !second) return false;
            auto& clock = getTimeManager();
            auto due = [&]() { return ev->chargingDecisionDue(rear, front); };
            auto select = [&]() {
                return ev->commitChargingRoute(
                    ev->selectChargingRoute(&VehicleEV::evalByCost, rear, front));
            };
            ev->setRunningToCharge(true);
            if (getGVManager().getNumeric("CS_SWITCH_MIN_GAIN") > 0)
            {
                ev->addBatteryRemain(25 * 3600000.0 - ev->batteryRemain());
                VehicleEV::ChargingCandidates candidates;
                auto decide = [&]() {
                    return ev->selectChargingRoute(&VehicleEV::evalByCost, rear, front, &candidates);
                };
                const auto original = ev->globalRoute()->gates();
                const auto initial = decide();
                if (initial.target != first || !ev->commitChargingRoute(initial)) return false;
                const double service = candidates.costs[0].chargeSeconds;
                const double delta = candidates.costs[1].total() - candidates.costs[0].total();
                const double power = first->batteryPowerKW();
                if (delta <= 0 || service <= 0) return false;
                auto check = [&](ulint now, double gain, CSNodeFast* expected) {
                    clock.setTime(now);
                    // Adjust service duration to set the advantage of B over A.
                    first->setOutPower(power * service / (service + delta + gain));
                    const auto proposal = decide();
                    const auto& costs = candidates.costs;
                    const auto& gates = proposal.gates;
                    return std::abs(costs[0].total() - costs[1].total() - gain) < 1e-8
                        && proposal.target == expected && ev->commitChargingRoute(proposal)
                        && ev->globalRoute()->gates() == original
                        && std::count(gates.begin(), gates.end(), expected) == 1;
                };
                if (!check(12000, 3, first) || !check(61199, 3, first)
                    || !check(61200, 1, first) || !check(61300, -1, first)) return false;
                const bool keep = getGVManager().getFlag("FLAG_KEEP_CHARGING_TARGET");
                if (!check(61400, 3, keep ? first : second)
                    || !check(61500, 3, keep ? first : second)) return false;
                (keep ? first : second)->setOutPower(0);
                clock.setTime(61600);
                return select() && ev->targetCS() == (keep ? second : first)
                    && ev->globalRoute()->gates() == original;
            }
            if (!due() || !select() || ev->targetCS() != first) return false;
            clock.setTime(1799900);
            if (!getGVManager().getFlag("FLAG_GATE_CS_RESELECTION"))
            {
                return due() && select() && !due();
            }
            if (due()) return false;
            clock.setTime(1800100);
            first->renewEstimatedWaitingTime();
            clock.setTime(1805000);
            ev->requestChargingDecision(Schedule::Deferred);
            clock.setTime(1812000);
            if (!due() || !select() || due() || ev->targetCS() != first) return false;

            // Closure must pierce the interval, without another decision on the same exit.
            clock.setTime(1813000);
            ev->requestChargingDecision(Schedule::Information);
            if (due()) return false;
            first->setOutPower(0);
            if (!due() || !select() || ev->targetCS() != second || due()) return false;

            // Admission, cancellation and direct travel cancel pending requests.
            ev->requestChargingDecision(Schedule::Deferred);
            ev->enterCS(second, clock.time());
            ev->setWaiting(true);
            clock.setTime(3700000);
            if (due()) return false;
            ev->setWaiting(false);
            ev->setChargingInCS(true);
            if (due()) return false;
            ev->setChargingInCS(false);
            if (due()) return false;
            ev->requestChargingDecision(Schedule::Information);
            ev->setRunningToCharge(false);
            ev->setRunningToCharge(true);
            if (due()) return false;
            ev->requestChargingDecision(Schedule::Deferred);
            const auto direct = ev->trialChargingRoute(rear, front, ev->globalRoute()->goal());
            if (!ev->commitChargingRoute(direct)) return false;
            clock.setTime(7200000);
            ev->requestChargingDecision(Schedule::Information);
            return !due();
        }
    };
}

int main(int argc, char* argv[])
{
    Driver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    if (!checkClock() || !app.run())
    {
        std::cerr << "Charging schedule mismatch\n";
        return 2;
    }
    return 0;
}

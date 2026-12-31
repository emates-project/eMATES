#pragma once

#include "EVChargingCurve.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

// 希望量は電池側 [J]、課金量は交流側 [kWh]。実績は各訪問で別に積算する。
// Requests are battery-side [J]. Bill the metered AC input [kWh] per visit.
namespace charging_quantity
{
    constexpr double kWh = 3600000;

    struct Policy
    {
        double pricePerKWh, laterPricePerKWh;
        double targetSOC, finalSOC;
        double maxSeconds, budgetYen;
        double valuePerSecond;
    };

    struct Demand
    {
        double netJ = 0, peakJ = 0;
        void consume(double joules)
        {
            netJ += joules;
            peakJ = std::max(peakJ, netJ);
        }
    };

    struct Plan
    {
        bool enabled = false, feasible = false;
        double requestJ = 0, targetJ = 0, minimumJ = 0;
        double billedKWh = 0, pricePerKWh = 0, paymentYen = 0;
        double serviceSeconds = 0, laterJ = 0, laterPaymentYen = 0, laterSeconds = 0;
        double maxSeconds = 0, budgetYen = 0;
        double totalYen(double valuePerSecond) const
        {
            return paymentYen + laterPaymentYen + valuePerSecond * (serviceSeconds + laterSeconds);
        }
    };

    inline double budgetLimitJ(double budget, double price, double efficiency)
    {
        return budget > 0 && price > 0 ? budget / price * kWh * efficiency
                                       : std::numeric_limits<double>::infinity();
    }

    // 最も消費の多い途中地点にも予備量を残す。後続区間の実際の予測は各候補で再検査。
    // Cover the worst prefix even when a later descent recovers energy. Replay every proposal.
    inline std::vector<Plan> proposals(
        const Policy& policy, double capacityJ, double arrivalJ, double reserveJ,
        double kW, double efficiency, const Demand& onward,
        const ev_energy::ChargingCurve* curve = nullptr,
        double maxTargetJ = std::numeric_limits<double>::infinity())
    {
        if (!(kW > 0) || !(efficiency > 0 && efficiency <= 1)
            || !(arrivalJ > 0 && arrivalJ < capacityJ && arrivalJ >= reserveJ)) return {};
        const double minimum = onward.peakJ + std::max(0.001, reserveJ);
        const double needed = onward.netJ + capacityJ * policy.finalSOC;
        const auto& acceptance = ev_energy::acceptance(curve);
        double cap = std::min({capacityJ, maxTargetJ, arrivalJ + budgetLimitJ(
            policy.budgetYen, policy.pricePerKWh, efficiency)});
        if (policy.maxSeconds > 0)
        {
            const auto charge = acceptance.integrate(capacityJ, arrivalJ, cap, kW, policy.maxSeconds);
            cap = std::min(cap, arrivalJ + charge.joules);
        }
        if (cap < minimum) return {};
        std::vector<double> targets {
            minimum, std::min(cap, needed), std::min(cap, capacityJ * policy.targetSOC)};
        std::sort(targets.begin(), targets.end());
        std::vector<Plan> result;
        for (double target : targets)
        {
            if (target <= arrivalJ || target < minimum
                || (!result.empty() && result.back().targetJ == target)) continue;
            Plan plan;
            plan.enabled = true;
            plan.targetJ = target;
            plan.minimumJ = minimum;
            plan.requestJ = target - arrivalJ;
            plan.pricePerKWh = policy.pricePerKWh;
            plan.billedKWh = plan.requestJ / efficiency / kWh;
            plan.paymentYen = plan.pricePerKWh * plan.billedKWh;
            plan.serviceSeconds = acceptance.integrate(capacityJ, arrivalJ, target, kW).seconds;
            plan.laterJ = std::max(0.0, needed - target);
            plan.laterPaymentYen = policy.laterPricePerKWh * plan.laterJ / kWh;
            plan.maxSeconds = policy.maxSeconds;
            plan.budgetYen = policy.budgetYen;
            result.push_back(plan);
        }
        return result;
    }

    // 同額なら小さい希望量を残す。各施設は抽選に1回だけ参加する。
    // Quantities arrive in ascending order. Prefer the smaller purchase on ties.
    template<class Score>
    Plan chooseByCost(const std::vector<Plan>& plans, Score score)
    {
        Plan best;
        best.enabled = true;
        double bestCost = std::numeric_limits<double>::infinity();
        for (auto plan : plans)
        {
            const double cost = score(plan);
            if (!std::isfinite(cost) || cost >= bestCost) continue;
            best = plan;
            best.feasible = true;
            bestCost = cost;
        }
        return best;
    }

    template<class Replay>
    Plan choose(const std::vector<Plan>& plans, double valuePerSecond, Replay replay)
    {
        return chooseByCost(plans, [&](Plan& plan) {
            return replay(plan) ? plan.totalYen(valuePerSecond)
                                : std::numeric_limits<double>::infinity();
        });
    }

    struct Session
    {
        Plan plan;
        double confirmedJ = 0, acceptedJ = 0, billedKWh = 0, seconds = 0;
        const char* reason = "in_progress";
        double paymentYen() const { return billedKWh * plan.pricePerKWh; }
        double shortfallJ() const { return std::max(0.0, confirmedJ - acceptedJ); }
        double remainingSeconds() const
        {
            return plan.maxSeconds > 0 ? std::max(0.0, plan.maxSeconds - seconds)
                                        : std::numeric_limits<double>::infinity();
        }
        double remainingBudgetJ(double efficiency) const
        {
            if (!(plan.budgetYen > 0)) return std::numeric_limits<double>::infinity();
            const double remaining = plan.budgetYen - paymentYen();
            return remaining <= 0 ? 0 : budgetLimitJ(remaining, plan.pricePerKWh, efficiency);
        }
    };
}

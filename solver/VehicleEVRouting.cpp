/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "VehicleEV.hpp"
#include "EVRouteForecast.hpp"
#include "AppMates.hpp"
#include "CSNodeBase.hpp"
#include "CSNodeFast.hpp"
#include "GVManager.hpp"
#include "LinkFlowRecord.hpp"
#include "RoadMap.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include <AmuLineSegment.hpp>
#include <algorithm>
#include <cmath>

const char* VehicleEV::ChargingRouteTrial::reason() const
{
    switch (status)
    {
    case Status::Valid:             return "feasible";
    case Status::NoRoute:           return "no_route";
    case Status::InvalidInput:      return "invalid_input";
    case Status::BatteryInfeasible:
        return alternatives == Alternatives::Incomplete
            ? "search_incomplete" : "battery_infeasible";
    case Status::MissingForecast:   return "missing_forecast";
    case Status::Unavailable:       return "unavailable";
    case Status::ContinuationUnavailable: return "continuation_unavailable";
    }
    return "invalid_input";
}

EVRouteForecast::EVRouteForecast(
    const VehicleEV& ev, const Intersection* target,
    const std::vector<const Intersection*>& gates, double targetJ)
    : _decisionMs(AppMates::getTimeManager().time()),
      _threshold(AppMates::getGVManager().getFlag("FLAG_USE_EV_LINK_ENERGY")
          ? static_cast<std::size_t>(AppMates::getGVManager().getNumeric("EV_LINK_ENERGY_MIN_SAMPLES"))
          : 0),
      _ev(ev), _body(*static_cast<const VehicleEVBodyProperty*>(ev.body())),
      _station(dynamic_cast<const CSNodeBase*>(target)), _gates(gates),
      _service(_station && target != gates.back()
          ? std::find(gates.begin(), gates.end(), target) - gates.begin() : gates.size()),
      _targetJ(targetJ)
{
}

double VehicleEV::routingReserveJ() const
{
    const double reserve = AppMates::getGVManager().getNumeric("EV_ROUTING_RESERVE_SOC");
    return static_cast<const VehicleEVBodyProperty*>(body())->energyAtSOC(reserve);
}

EVRouteForecast::State EVRouteForecast::initial() const
{
    return {{_ev.batteryRemain(), _body.batteryCapacityWs(), _ev.routingReserveJ()},
            static_cast<double>(_decisionMs), 0, 0, false};
}

EVLinkEnergy::Estimate EVRouteForecast::_estimate(
    const LinkFlowRecord* flow, int movement, double physicalJ) const
{
    if (!_threshold || !flow || !std::isfinite(physicalJ))
    {
        return {physicalJ, 0, EVLinkEnergy::Estimate::Basis::Physical};
    }
    return flow->energy().estimate(_decisionMs, {*_body.type(), movement}, _threshold, physicalJ);
}

EVRouteForecast::Status EVRouteForecast::advance(
    State& state, const Intersection* previous, const Intersection* from,
    const Intersection* to, const Section*& failed,
    VehicleEV::ChargingRouteTrial::Visit* visit, Energy* energy) const
{
    if (energy) *energy = {};
    auto& budget = state.budget;
    const double capacity = budget.capacityJ;
    const auto* section = from->nextSection(to);
    failed = section;
    if (!section)
    {
        return Status::NoRoute;
    }
    if (!previous)
    {
        if (!std::isfinite(capacity) || capacity <= 0 || !std::isfinite(budget.remainingJ)
            || !std::isfinite(_body.mechanicalLoss()) || _body.mechanicalLoss() <= 0)
        {
            return Status::MissingForecast;
        }
        const bool optionalService = _station && _service == _gates.size()
            && AppMates::getGVManager().getFlag("FLAG_COMPARE_CHARGING_ACTIONS");
        if (_station && !optionalService && !_station->availableForCharging())
        {
            failed = nullptr;
            return Status::Unavailable;
        }
    }
    else
    {
        // 交差点内は直前の単路に帰属する。終点には流出がない。
        // Charge the junction once to the incoming section. No crossing at the goal.
        failed = previous->nextSection(from);
        const int in = from->direction(previous);
        const int out = from->direction(to);
        if (in < 0 || out < 0)
        {
            return Status::NoRoute;
        }
        const double crossingMs = from->length(in, out) / state.speed;
        const double crossingJ = ev_energy::cruiseDemandJ(
            _body, state.speed, 0, crossingMs, _ev.accessoryPowerW(),
            _body.socForEnergy(budget.remainingJ));
        // CS出庫は交差点通過とは別のため、通過車の実績は使わない。
        // Station departures cannot use measurements from through traffic.
        const auto* incoming = _threshold && !state.servedHere ? from->linkFlowRecord(in) : nullptr;
        const auto crossing = _estimate(incoming, incoming ? incoming->movement(out) : 0, crossingJ);
        if (energy) energy->crossing = crossing;
        if (!std::isfinite(crossing.joules))
        {
            return Status::MissingForecast;
        }
        if (!budget.consume(crossing.joules))
        {
            return Status::BatteryInfeasible;
        }
        state.timeMs += crossingMs;
        failed = section;
    }
    const bool up = section->isUp(from, to);
    const double limit = section->speedLimitAt(up, state.timeMs) / 3600.0; // m/ms
    const double length = section->length();
    const double travelled = !previous && section == _ev.location()->section()
        ? _ev.location()->distanceFromInflowBorder() : 0;
    const double metres = std::max(0.0, length - std::max(0.0, travelled));
    const auto* record = section->linkFlowRecord(up);
    // 無交通時の推定値は現在の制限速度に基づく。規制解除後の実績として扱わない。
    // An empty window reflects the current limit. Use the entry-time limit instead.
    double observedMs = 0;
    if (_threshold && record)
    {
        const auto* window = record->energy().windowAt(_decisionMs);
        if (window) observedMs = window->travelMs;
    }
    else if (record && record->densityInSection() > 0)
    {
        observedMs = record->estimatedTravelTimeInSection();
    }
    if (!std::isfinite(limit) || limit <= 0 || !std::isfinite(length) || length <= 0
        || !std::isfinite(travelled) || !std::isfinite(observedMs) || observedMs < 0)
    {
        return Status::MissingForecast;
    }

    // 未観測なら制限速度を使い、直前の予測残量で電費を求める。
    // Use observed travel time or free flow and the projected entry SoC.
    state.speed = observedMs > 0 ? std::min(limit, length / observedMs) : limit;
    const double grade = amu::geometry::AmuLineSegment(from->center(), to->center()).gradient();
    const double soc = _body.socForEnergy(budget.remainingJ);
    double travelMs = metres / state.speed;
    ev_energy::SectionForecast leg {};
    if (!previous && section == _ev.location()->section()
        && AppMates::getGVManager().getFlag("FLAG_FORECAST_EV_ACCELERATION"))
    {
        // 実績値への二重加算を避け、物理推定部分だけを置換する。
        // Replace the physical estimate before blending, never add to observed totals.
        leg = ev_energy::firstSection(
            _body, _ev.velocity(), limit, metres, grade, _ev.accessoryPowerW(), soc,
            observedMs * (metres / length));
        travelMs = leg.durationMs;
        state.speed = leg.exitSpeed;
    }
    else
    {
        leg.demandJ = ev_energy::cruiseDemandJ(
            _body, state.speed, grade, travelMs, _ev.accessoryPowerW(), soc);
    }
    // 区間途中からの残距離には、単路全体の実績を流用しない。
    // Whole-section samples are unsuitable for the remainder of a partial section.
    const auto demand = _estimate(travelled > 0 ? nullptr : record, EVLinkEnergy::SectionKey, leg.demandJ);
    if (energy) energy->section = demand;
    if (!std::isfinite(demand.joules))
    {
        return Status::MissingForecast;
    }
    const bool split = leg.launchJ != 0 && demand.basis == EVLinkEnergy::Estimate::Basis::Physical;
    if (!(split ? leg.consume(budget) : budget.consume(demand.joules)))
    {
        return Status::BatteryInfeasible;
    }
    state.timeMs += travelMs;

    state.servedHere = false;
    if (state.nextGate < _gates.size() && _gates[state.nextGate] == to)
    {
        const bool stop = state.nextGate == _service;
        const bool terminal = visit && _service == _gates.size()
            && (state.nextGate + 1 == _gates.size()
                || (_gates.size() == 2 && _gates.front() == _gates.back()));
        if (visit && (stop || terminal))
        {
            visit->approach = from;
            visit->arrivalMs = visit->departureMs = state.timeMs;
            visit->arrivalJ = visit->departureJ = budget.remainingJ;
        }
        if (stop || (terminal && _station && _station->availableForCharging()))
        {
            const double targetJ = stop && _targetJ >= 0
                ? _targetJ : _body.energyAtSOC(CSNodeBase::chargingTargetSOC());
            const double seconds = _station->arrivalCharge(
                _body, budget.remainingJ, targetJ).seconds;
            // 到着予測時刻に未配信の情報を先読みしない。
            // Query at the decision instant, never at the projected arrival.
            const auto report = _station->waitingInformation(
                _ev.canReceiveWaitingInfo(), AppMates::getTimeManager().time());
            const double wait = report.seconds;
            if (visit)
            {
                visit->serviceSeconds = seconds;
                visit->wait = report;
                visit->departureMs += (seconds + wait) * 1000.0;
                visit->departureJ = std::max(budget.remainingJ, targetJ);
            }
            // 目的地での給電は後続走行の制約にしない。
            // No onward leg depends on service at the destination.
            if (stop && (!std::isfinite(seconds) || !std::isfinite(wait) || wait < 0))
            {
                return Status::MissingForecast;
            }
            if (stop)
            {
                state.timeMs += (seconds + wait) * 1000.0;
                budget.remainingJ = std::max(budget.remainingJ, targetJ);
                state.servedHere = true;
            }
        }
        ++state.nextGate;
    }
    failed = nullptr;
    return Status::Valid;
}

EVRouteForecast::Status EVRouteForecast::finish(
    const State& state, const Intersection* approach, const Intersection* exit,
    VehicleEV::ChargingRouteTrial* trial) const
{
    const auto* selected = _ev.departureContinuation();
    if (!trial && !selected) return Status::Valid;
    if (trial)
    {
        trial->terminalTimeMs = state.timeMs;
        trial->terminalEnergyJ = state.budget.remainingJ;
    }
    const auto* map = _ev.location()->roadMap();
    if (!map || map->externalCS().empty())
        return selected ? Status::ContinuationUnavailable : Status::Valid;
    auto options = map->externalCS().forecast(exit->id(), approach->id(),
                                               state.timeMs, state.budget, _body.chargingCurve());
    // 出庫時は選んだ行程を再検査する。別の施設・無充電へ暗黙に切り替えない。
    // Recheck the chosen continuation on departure without silently substituting another.
    const bool accepted = !selected || std::any_of(
        options.plans.begin(), options.plans.end(), [&](const ev_external::Plan& plan)
    {
        return plan.feasible() && plan.key() == *selected;
    });
    if (trial) trial->external = std::move(options);
    return accepted ? Status::Valid : Status::ContinuationUnavailable;
}

// 試算中は車両・経路・施設の状態を変更しない。
// Forecast only. Never mutate the EV, route or station.
VehicleEV::ChargingRouteTrial::Status VehicleEV::_checkRouteEnergy(
    const Route& route, std::size_t first, const Intersection* target,
    const std::vector<const Intersection*>& gates, const Section*& failedSection,
    ChargingRouteTrial* trial, double fixedTargetJ) const
{
    // 階層展開後もキャッシュ再利用時も、残量判定は車両・時刻ごとに行う。
    // Replay physical sections for this EV and time, including on cache hits.
    failedSection = nullptr;
    const auto& gv = AppMates::getGVManager();
    const bool enabled = gv.getFlag("FLAG_SELECT_CS_QUANTITY");
    // 満車で拒否された場合の代替経路は常に残量を検査する。
    // Always verify the energy budget of a replacement after refused admission.
    if (!enabled && !_recoveringAdmission && !gv.getFlag("FLAG_CHECK_EV_ROUTE_ENERGY"))
    {
        // 給電できない施設は互換設定でも選べない。
        // A station can lose power between proposal and commitment.
        const auto* station = dynamic_cast<const CSNodeBase*>(target);
        return station && !station->availableForCharging()
            ? ChargingRouteTrial::Status::Unavailable : ChargingRouteTrial::Status::Valid;
    }
    if (trial) trial->energyChecked = true;
    const auto* fast = enabled && trial && fixedTargetJ < 0 && !gates.empty()
        && target != gates.back() ? dynamic_cast<const CSNodeFast*>(target) : nullptr;
    // まず容量まで補えると仮定して後続の各区間の消費を記録する。
    // The capacity envelope supplies onward demands. Only a verified plan can be committed.
    if (fast) fixedTargetJ = static_cast<const VehicleEVBodyProperty*>(body())->batteryCapacityWs();
    else if (fixedTargetJ < 0 && !trial && target == targetCS() && _quantity.enabled)
        fixedTargetJ = _quantity.targetJ;
    charging_quantity::Demand demand;
    const EVRouteForecast forecast(*this, target, gates, fixedTargetJ);
    auto state = forecast.initial();
    const auto& path = route.intersections();
    for (std::size_t i = first; i + 1 < path.size(); ++i)
    {
        EVRouteForecast::Energy energy {};
        const bool onward = fast && trial->visit.approach;
        const auto status = forecast.advance(
            state, i == first ? nullptr : path[i - 1], path[i], path[i + 1], failedSection,
            trial ? &trial->visit : nullptr, onward ? &energy : nullptr);
        if (status != ChargingRouteTrial::Status::Valid)
        {
            return status;
        }
        if (onward)
        {
            demand.consume(energy.crossing.joules);
            demand.consume(energy.section.joules);
        }
    }
    if (fast)
    {
        using namespace charging_quantity;
        const Policy policy {gv.getNumeric("CS_QUANTITY_PRICE_PER_KWH"),
            gv.getNumeric("CS_QUANTITY_LATER_PRICE_PER_KWH"),
            gv.getNumeric("CS_QUANTITY_TARGET_SOC"), gv.getNumeric("CS_QUANTITY_FINAL_SOC"),
            gv.getNumeric("CS_QUANTITY_LIMIT_SECONDS"), gv.getNumeric("CS_QUANTITY_BUDGET_YEN"),
            gv.getNumeric("CS_QUANTITY_YEN_PER_SECOND")};
        const auto& evBody = *static_cast<const VehicleEVBodyProperty*>(body());
        const double arrivalJ = trial->visit.arrivalJ;
        // 共有時に時間内で達成できる量を先に求め、満たせない候補だけで終わらせない。
        // Bound proposals by shared delivery before rejecting overlong requests.
        double maxTargetJ = state.budget.capacityJ;
        if (policy.maxSeconds > 0 && std::isfinite(fast->sitePowerKW()))
            maxTargetJ = arrivalJ + fast->arrivalCharge(
                evBody, arrivalJ, maxTargetJ, policy.maxSeconds).joules;
        const auto plans = proposals(
            policy, state.budget.capacityJ, arrivalJ, state.budget.reserveJ,
            fast->batteryPowerKW(), fast->chargingEfficiency(), demand,
            evBody.chargingCurve(), maxTargetJ);
        // 固定した物理経路を各希望量で再生する。探索と抽選は行わない。
        // Replay the fixed path for each quantity with no new route search or draw.
        std::vector<ChargingRouteTrial> checked;
        checked.reserve(plans.size());
        const auto unavailable = std::numeric_limits<double>::infinity();
        const bool actions = gv.getFlag("FLAG_COMPARE_CHARGING_ACTIONS");
        // 行動の比較時には数量の比較にも同じ時間価値と終端不足費用を使う。
        // Rank quantities with the same time and terminal values as the final actions.
        const charging_action::Rates rates {
            gv.getNumeric("EV_ACTION_YEN_PER_SECOND"),
            gv.getNumeric("EV_ACTION_SHORTFALL_YEN_PER_KWH"), 0
        };
        const double finalJ = state.budget.capacityJ * gv.getNumeric("EV_ACTION_TERMINAL_SOC");
        const auto best = chooseByCost(plans, [&](Plan& plan) {
            ChargingRouteTrial test;
            const Section* failed = nullptr;
            if (_checkRouteEnergy(route, first, target, gates, failed, &test, plan.targetJ)
                != ChargingRouteTrial::Status::Valid)
                return unavailable;
            if (std::isfinite(fast->sitePowerKW()))
            {
                plan.serviceSeconds = test.visit.serviceSeconds;
                if (plan.maxSeconds > 0 && plan.serviceSeconds > plan.maxSeconds + 1e-8)
                    return unavailable;
            }
            plan.laterJ = std::max(0.0, state.budget.capacityJ * policy.finalSOC - test.terminalEnergyJ);
            plan.laterPaymentYen = plan.laterJ / kWh * policy.laterPricePerKWh;
            const double elapsed = (test.terminalTimeMs - AppMates::getTimeManager().time()) / 1000.;
            double score = actions
                ? rates.total(plan.paymentYen, elapsed, 0, plan.laterPaymentYen, 0,
                              std::max(0., finalJ - test.terminalEnergyJ - plan.laterJ))
                : plan.totalYen(policy.valuePerSecond);
            if (test.external.boundary)
            {
                // 明示された域外行程があれば一律の次回単価と重ねない。
                // Explicit continuations replace the flat later-price assumption.
                score = unavailable;
                for (const auto& next : test.external.plans)
                {
                    if (!next.feasible()) continue;
                    const double seconds = next.travelSeconds + next.waitSeconds + next.serviceSeconds;
                    const double cost = actions
                        ? rates.total(plan.paymentYen, elapsed, 0, next.costYen, seconds, next.shortfallJ)
                        : plan.paymentYen + next.costYen
                            + (plan.serviceSeconds + seconds) * policy.valuePerSecond;
                    if (!(cost < score)) continue;
                    score = cost;
                    test.action.continuation = next.key();
                    plan.laterJ = next.chargeJ;
                    plan.laterPaymentYen = next.costYen;
                    plan.laterSeconds = seconds;
                }
            }
            if (!std::isfinite(score) || score >= charging_choice::maxCost) return unavailable;
            test.visit.quantity = plan;
            checked.push_back(std::move(test));
            return score;
        });
        trial->visit.quantity = best;
        if (!best.feasible) return ChargingRouteTrial::Status::Unavailable;
        for (const auto& test : checked)
        {
            if (test.visit.quantity.targetJ != best.targetJ) continue;
            trial->visit = test.visit;
            trial->visit.quantity = best;
            trial->terminalTimeMs = test.terminalTimeMs;
            trial->terminalEnergyJ = test.terminalEnergyJ;
            trial->external = test.external;
            trial->action.continuation = test.action.continuation;
            break;
        }
    }
    else if (path.size() >= 2)
    {
        return forecast.finish(state, path[path.size() - 2], path.back(), trial);
    }
    return ChargingRouteTrial::Status::Valid;
}

/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeBase.hpp"
#include "CSNodeFast.hpp"
#include "CSNodeNormal.hpp"
#include "EVRouteForecast.hpp"
#include "RoadMap.hpp"
#include "Section.hpp"
#include "VehicleEV.hpp"
#include "TrialArrivalBatch.hpp"
#ifdef EMATES_CS_BENCHMARK
#include "test/cs_benchmark.hpp"
#endif
#include "VehicleEVActor.hpp"
#include "ChargingLogit.hpp"
#include <sstream>
#include "VehicleEVBodyProperty.hpp"
#include "VehicleEVEnergy.hpp"
#include "RouterAStarHierarchy.hpp"
#include "AppMates.hpp"
#include "TimeManager.hpp"
#include <AmuConverter.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>

using std::cout;
using std::endl;
using namespace amu::converter;

//==================================================
VehicleEV::VehicleEV() : _chargingTriggerSOC(chargingTriggerSOC()), _choiceEngine(_rng.seed())
{
    // EV用のインスタンスを使う必要がある関数は、明示的にここで初期化する
    _body.reset(new VehicleEVBodyProperty);
    _actor.reset(new VehicleEVActor);

    _body->setVehicle(this);
    _behavior.setVehicle(this);
    _decision.setVehicle(this);
    _localRoute.setVehicle(this);
    _location.setVehicle(this);
    _scene.setVehicle(this);

    _perceiver.setVehicle(
        this, &_behavior, _body.get(), &_decision, &_globalRoute, &_localRoute,
        &_location, &_scene);
    _lcPerceiver.setVehicle(
        this, &_behavior, _body.get(), &_decision, &_localRoute, &_location, &_scene,
        &_localRouter);
    _determiner.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _lcDeterminer.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _actor->setVehicle(
        this, &_behavior, _body.get(), &_decision, &_globalRoute, &_localRoute,
        &_location, &_scene, &_localRouter, &_blinker);
    _lcActor.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _localRouter.setVehicle(this, &_globalRoute, &_localRoute);

    _localRoute.clearLocalRoute();
    _preferredNetworkRank = INT_MAX;
    _blinker.setNone();

#ifdef INCLUDE_PEDESTRIANS
    _pedExt = new VehiclePedExt();
    _pedExt->setVehicle(
        this, &_behavior, _body.get(), &_globalRoute, &_location, &_scene);
    _perceiver.setPedExt(_pedExt);
#endif //INCLUDE_PEDESTRIANS

    // 一定確率で、CSの待ち状況を確認できるようにする
    double rnd = randomNumberGenerator()->uniform();
    double receiveRate = AppMates::getGVManager().getNumeric("RECEIVE_WAITING_INFO_RATE");
    _canReceiveWaitingInfo = (rnd < receiveRate);
}

//====================================================================
void VehicleEV::setChargingInCS(bool state)
{
    if (_isChargingInCS == state)
    {
        return;
    }

    // 充電開始時刻を登録
    if (state)
    {
        if (!_visits.empty() && _visits.back().stage == ChargingVisit::Stage::Waiting)
        {
            auto& visit = _visits.back();
            visit.start = AppMates::getTimeManager().time();
            visit.stage = ChargingVisit::Stage::Charging;
        }

        // 直後のperceiveを抑制するためにsleepにする
        _behavior.setSleepDuration(AppMates::getTimeManager().unit());
    }
    _isChargingInCS = state;
    _swapTime = 1;
}

//====================================================================
VehicleEV::BatteryChange VehicleEV::addBatteryRemain(double requestedJ)
{
    // 残量の直接設定は走行・充電の観測対象外。
    // Direct battery adjustments are not road or station observations.
    beginEnergyStep();
    const double capacityJ
        = static_cast<const VehicleEVBodyProperty*>(_body.get())->batteryCapacityWs();
    const double beforeJ = _batteryRemain;
    const double targetJ = beforeJ + requestedJ;
    _batteryRemain = std::max(0.0, std::min(targetJ, capacityJ));
    _lastBatteryChange = {_batteryRemain - beforeJ, std::max(0.0, targetJ - capacityJ),
                          std::max(0.0, -targetJ)};
    return _lastBatteryChange;
}

//====================================================================
double VehicleEV::applyStationEnergy(double requestedJ, double efficiency)
{
    if (!std::isfinite(requestedJ) || requestedJ < 0 || !CSNodeBase::validEfficiency(efficiency))
    {
        throw std::invalid_argument("Invalid charging energy or efficiency");
    }
    const double deliveredJ = addBatteryRemain(requestedJ).deltaJ;
    setChargingEnergy(deliveredJ / efficiency, deliveredJ);
    _energyKind = StepEnergy::Kind::Station;
    return deliveredJ;
}

//====================================================================
VehicleEV::StepEnergy VehicleEV::stepEnergy() const
{
    StepEnergy step;
    step.kind = _energyKind;
    if (step.kind == StepEnergy::Kind::None) return step;
    step.change = _lastBatteryChange;
    if (step.hasRoadSample()) step.drive = _lastDrivingEnergy;
    else step.station = _lastChargingEnergy;
    return step;
}

//====================================================================
double VehicleEV::SOC() const
{
    return static_cast<const VehicleEVBodyProperty*>(_body.get())->socForEnergy(_batteryRemain);
}

//====================================================================
double VehicleEV::chargingTriggerSOC()
{
    return AppMates::getGVManager().getNumeric("EV_CHARGING_TRIGGER_SOC");
}

//====================================================================
void VehicleEV::setInitialSOC()
{
    // OD距離に応じて初期SoCを変化させる
    double rnd = randomNumberGenerator()->uniform();
    //rnd = (rnd * 0.6) + 0.3 * (getOdDistance() / _maxOD);

    if (rnd >= 0.531)
    {
        _initialSOC = 0.8;
    }
    else if (rnd >= 0.129) // rnd < 0.531は前の条件から保証されている
    {
        _initialSOC = 0.75;
    }
    else if (rnd >= 0.08)
    {
        _initialSOC = 0.7;
    }
    else if (rnd >= 0.036)
    {
        _initialSOC = 0.65;
    }
    else if (rnd >= 0.029)
    {
        _initialSOC = 0.6;
    }
    else if (rnd >= 0.009)
    {
        _initialSOC = 0.55;
    }
    else if (rnd >= 0.006)
    {
        _initialSOC = 0.5;
    }
    else
    {
        _initialSOC = 0.20;
    }

    // 初期SOCに基づいて、電力残量を計算
    _batteryRemain = static_cast<const VehicleEVBodyProperty*>(_body.get())->energyAtSOC(_initialSOC);
    _lastBatteryChange = {};
    _lastDrivingEnergy = {};
    beginEnergyStep();
}

//======================================================================
double VehicleEV::BC(){
    return -1.0 * SOC() + 2.0;
}

//======================================================================
double VehicleEV::regenerativeRate() const
{
    assert(_behavior.velocity() >= 0);

    return ev_energy::legacyRecoveryRate(_behavior.accel());
}

//======================================================================
double VehicleEV::accessory() const
{
    return accessoryPowerW() * (AppMates::getTimeManager().unit() / 1000.0);
}

//======================================================================
VehicleEV::BatteryChange VehicleEV::applyDrivingEnergy(double workJ)
{
    const auto* body = static_cast<const VehicleEVBodyProperty*>(_body.get());
    const double ms = AppMates::getTimeManager().unit();
    _lastDrivingEnergy = ev_energy::drivingEnergy(
        *body, workJ, velocity(), accel(), ms, body->socForEnergy(_batteryRemain), accessoryPowerW());
    // 記録は走行ステップだけ。参照・経路予測では積算しない。
    // Record once on the driving path. Queries and forecasts are read-only.
    _auxiliaryEnergy.record(_auxiliaryPower, ms / 1000.0, velocity() == 0);
    // 補機と回生を相殺した後に1回だけ残量の上下限を適用する。
    // Apply limits once, after balancing regeneration against accessories.
    const auto change = addBatteryRemain(-_lastDrivingEnergy.demandJ());
    _energyKind = StepEnergy::Kind::Road;
    return change;
}

//======================================================================
double VehicleEV::CSCost::total() const
{
    // 秒数は加算せず、重み付け後の各項だけを1回ずつ加える。
    // Sum only the weighted terms, once each. Keep raw seconds for reporting.
    const double sum = route + chargeTime + yen + waitCost;
    return route < MAX_COST && std::isfinite(sum) && sum < MAX_COST ? sum : MAX_COST;
}

const char* VehicleEV::CSCost::deltaReason() const
{
    switch (delta)
    {
    case Delta::Available:   return "available";
    case Delta::NoDirect:    return "no_direct";
    case Delta::InvalidPlan: return "invalid_plan";
    default:                 return "not_tried";
    }
}

void VehicleEV::ChargingCandidates::add(const Intersection* candidate, const Intersection* goal,
                                       ChargingRouteTrial&& trial, const CSCost& cost)
{
    using charging_choice::Kind;
    if (trial.valid() && cost.total() < MAX_COST)
    {
        const auto kind = candidate != goal ? Kind::Fast
            : dynamic_cast<const CSNodeBase*>(goal) ? Kind::Destination : Kind::Direct;
        options.push_back({kind, candidate->id(), cost.total(), plans.size()});
    }
    // 失敗した候補も識別できるよう診断用コピーにだけ目標を保つ。
    // Preserve the requested target even in rejected diagnostic rows.
    trial.target = candidate;
    plans.push_back(std::move(trial));
    costs.push_back(cost);
}

void VehicleEV::ChargingCandidates::compareRoadCosts(const Intersection* goal)
{
    // 基準は今回の直行試算だけ。既走行分を引き直さない。
    // Use only this decision's direct trial. The route already excludes past travel.
    const auto direct = std::find_if(plans.begin(), plans.end(),
        [goal](const ChargingRouteTrial& trial) { return trial.target == goal; });
    using Delta = CSCost::Delta;
    for (std::size_t i = 0; i < plans.size(); ++i)
    {
        const auto& trial = plans[i];
        auto& cost = costs[i];
        if (!trial.valid()) cost.delta = Delta::InvalidPlan;
        else if (direct == plans.end()) cost.delta = Delta::NotTried;
        else if (!direct->valid()) cost.delta = Delta::NoDirect;
        else
        {
            cost.delta = Delta::Available;
            cost.deltaRoad = (trial.route.cost() - trial.passCostToGoal)
                - (direct->route.cost() - direct->passCostToGoal);
        }
    }
}

//======================================================================
bool VehicleEV::canKeepChargingRoute(
    const Intersection* rear, const Intersection* front, ChargingRouteTrial* failure) const
{
    return _canKeepPlan(_globalRoute.route(), _globalRoute.lastPassedIntersectionIndex(),
                        targetCS(), rear, front, failure);
}

bool VehicleEV::_canKeepPlan(
    const Route& active, int pos, const Intersection* target, const Intersection* rear,
    const Intersection* front, ChargingRouteTrial* failure, double fixedTargetJ) const
{
    const auto& path = active.intersections();
    if (!rear || !front || !active.isValid() || pos < 0
        || pos + 1 >= static_cast<int>(path.size())
        || path[pos] != rear || path[pos + 1] != front
        || path.back() != _globalRoute.goal())
    {
        return false;
    }

    // 既存経路の未走行部分だけを確認し、確率条件を再抽選しない。
    // Check the remaining path without resampling previously accepted roads.
    const auto gates = _globalRoute.gatesForChargingStop(front, target);
    auto next = gates.begin();
    const auto service = target && target != _globalRoute.goal()
        ? std::find(gates.begin(), gates.end(), target) : gates.end();
    bool served = false;
    for (size_t i = pos + 1; i < path.size(); ++i)
    {
        const auto* to = path[i];
        const auto* via = path[i - 1];
        const auto* from = i > size_t(pos + 1) ? path[i - 2] : nullptr;
        const auto* section = via->nextSection(to);
        const auto* station = dynamic_cast<const CSNodeFast*>(via);
        if (from && station && !station->allowsPassage() && !served)
        {
            return false;
        }
        const bool turnaround = served && station && station->deadend() && from == to;
        if (!section || section->entryRestriction(from, via, *_body->type())
            || (from && !turnaround && !via->hasValidPath(from, to)))
        {
            return false;
        }
        // 同じ施設を再び通る場合は、指定した訪問に限り通過規則を免除する。
        // A later crossing of the same station must satisfy its through policy.
        served = next != gates.end() && next == service && *next == to;
        if (next != gates.end() && *next == to)
        {
            ++next;
        }
    }
    // 探索の起点と終点が同じ場合は1回の到着でよい。
    // A terminal approach can be both the anchor and the final gate.
    if (next != gates.end() && !(gates.size() == 2 && front == gates.back()))
    {
        return false;
    }
    const Section* section = nullptr;
    const auto status = _checkRouteEnergy(active, pos, target, gates, section, nullptr, fixedTargetJ);
    if (failure && status != ChargingRouteTrial::Status::Valid)
    {
        failure->status = status;
        failure->failedSection = section;
    }
    return status == ChargingRouteTrial::Status::Valid;
}

//======================================================================
VehicleEV::ChargingRouteTrial VehicleEV::_trialChargingRoute(
    RouterBase* router, RandomNumberGenerator& samples, const Intersection* rear,
    const Intersection* front, const Intersection* target, TrialArrivalBatch* arrivals)
{
    ChargingRouteTrial result;
    if (!target || !rear || !front || _preferredNetworkRank <= 0
        || !rear->nextSection(front) || front->direction(rear) < 0
        || !front->numIn(front->direction(rear)))
    {
        return result;
    }
    // 給電できない施設は全戦略で経路探索・抽選の前に除外する。
    // Skip unusable service visits before route search or sampling in every strategy.
    const auto* station = dynamic_cast<const CSNodeBase*>(target);
    const bool optionalService = target == _globalRoute.goal()
        && AppMates::getGVManager().getFlag("FLAG_COMPARE_CHARGING_ACTIONS");
    if (station && !optionalService && !station->availableForCharging())
    {
        result.status = ChargingRouteTrial::Status::Unavailable;
        return result;
    }
    auto gates = _globalRoute.gatesForChargingStop(front, target);
    if (gates.size() < 2)
    {
        return result;
    }
    _prepareRouter(router);
    router->setRandomNumberGenerator(&samples);
    std::vector<double> costs;
    std::vector<unsigned int> passes;
    std::vector<double> passCosts;
    const double travelled = _location.section() == rear->nextSection(front)
        ? _location.distanceFromInflowBorder() : 0;
    RouterBase::TrialDraws draws;
    const Route route = router->searchTrial(
        rear, front, gates, costs, travelled, target, &passes, &passCosts, &draws, arrivals);
    const auto& path = route.intersections();
    // 探索器が理由を示さない失敗は、規制や電欠と断定しない。
    // No detailed diagnosis is available for a generic search failure.
    if (!route.isValid() || path.size() < 2 || path[0] != rear || path[1] != front
        || path.back() != _globalRoute.goal() || !std::isfinite(route.cost()))
    {
        result.status = ChargingRouteTrial::Status::NoRoute;
        return result;
    }
    const auto stop = target == gates.back() ? gates.end() - 1
        : std::find(gates.begin(), gates.end(), target);
    if (stop == gates.end() || costs.size() != gates.size()
        || passes.size() != gates.size() || passCosts.size() != gates.size())
    {
        return result;
    }
    result.roadFound = true;
    result.status = _checkRouteEnergy(route, 0, target, gates, result.failedSection, &result);
    if (result.status == ChargingRouteTrial::Status::BatteryInfeasible
        || result.status == ChargingRouteTrial::Status::ContinuationUnavailable)
    {
        const auto firstReason = result.reason();
        const auto* firstFailure = result.failedSection;
        // 追加の道路抽選で他の候補や車両の乱数列を変えない。
        // Keep any extra road draws local to this one candidate.
        RandomNumberGenerator extra;
        extra.setEngine(new auto(samples.engine()));
        _prepareRouter(router);
        router->setRandomNumberGenerator(&extra);
        const bool quantity = AppMates::getGVManager().getFlag("FLAG_SELECT_CS_QUANTITY")
            && target != gates.back() && dynamic_cast<const CSNodeFast*>(target);
        const double capacityJ = static_cast<const VehicleEVBodyProperty*>(body())->batteryCapacityWs();
        EVRouteForecast(*this, target, gates, quantity ? capacityJ : -1).findAlternative(
            *router, draws, rear, target, result);
        if (quantity && result.valid())
        {
            result.visit = ChargingRouteTrial::Visit();
            result.status = _checkRouteEnergy(
                result.route, 0, target, gates, result.failedSection, &result);
        }
        cout << "charging route trial veh " << id() << " CS " << target->id()
             << " first_path=" << firstReason << " section="
             << (firstFailure ? firstFailure->id() : "-")
             << " alternatives=" << result.alternativeResult() << endl;
        return result;
    }
    if (!result.valid())
    {
        return result;
    }
    result.costToTarget = costs[stop - gates.begin()];
    result.passesToTarget = passes[stop - gates.begin()];
    result.passesToGoal = passes.back();
    result.passCostToTarget = passCosts[stop - gates.begin()];
    result.passCostToGoal = passCosts.back();
    result.target = target;
    result.gates = std::move(gates);
    result.route = route;
    return result;
}

//======================================================================
VehicleEV::ChargingRouteTrial VehicleEV::trialChargingRoute(
    const Intersection* rear, const Intersection* front, const Intersection* target)
{
    RandomNumberGenerator samples;
    samples.setEngine(new auto(_rng.engine()));
    auto& manager = AppMates::getRouterManager();
    auto* router = manager.assignRouter();
    auto result = _trialChargingRoute(router, samples, rear, front, target);
    manager.releaseRouter(router);
    ChargingRouteTrial current;
    result.canKeepCurrent = canKeepChargingRoute(rear, front, &current);
    using Status = ChargingRouteTrial::Status;
    result.energyOnlyFailure = result.status == Status::BatteryInfeasible
        && result.failedSection && current.status == Status::BatteryInfeasible
        && current.failedSection;
    return result;
}

//======================================================================
void VehicleEV::requestChargingDecision(ChargingDecisionSchedule::Reason reason)
{
    if (isRunningToCharge() && !isWaiting() && !isChargingInCS()
        && (_deferred || (targetCS() && targetCS() != _globalRoute.goal())))
    {
        _chargingSchedule.request(reason, AppMates::getTimeManager().time());
    }
}

//======================================================================
bool VehicleEV::chargingDecisionDue(const Intersection* rear, const Intersection* front)
{
    if (!isRunningToCharge() || isWaiting() || isChargingInCS()) return false;
    auto& gv = AppMates::getGVManager();
    using Schedule = ChargingDecisionSchedule;
    const auto period = static_cast<ulint>(gv.getNumeric("CS_RESELECT_PERIOD_MS"));
    const auto minimum = static_cast<ulint>(gv.getNumeric("CS_RESELECT_MIN_INTERVAL_MS"));
    const bool updates = gv.getFlag("FLAG_CS_RESELECT_ON_INFO");
    if (!period && !minimum && !updates && !_chargingSchedule.pending()
        && !gv.getFlag("FLAG_PROACTIVE_CHARGING"))
    {
        // 既定では情報受信車の通常判断も直行後の挙動も変更しない。
        // Preserve legacy receiver decisions, including those after direct choices.
        return canReceiveWaitingInfo() || !targetCS() || !canKeepChargingRoute(rear, front);
    }
    if (targetCS() && targetCS() == _globalRoute.goal())
    {
        _chargingSchedule = {};
        return false;
    }

    const auto now = AppMates::getTimeManager().time();
    const auto* target = _deferred ? _deferred->plan.target : targetCS();
    const auto* station = dynamic_cast<const CSNodeFast*>(target);
    bool lastChance = false;
    if (!target)
    {
        _chargingSchedule.request(Schedule::Initial, now);
    }
    else
    {
        _chargingSchedule.periodic(now, period, gv.getFlag("FLAG_STAGGER_CS_RESELECTION"), id());
        // 配信済みかつ有効な現目標の更新だけを要求とする。
        // Only a fresh delivered report for this target is a new request.
        if (updates && station && _chargingSchedule.decided() && canReceiveWaitingInfo())
        {
            const auto info = station->waitingInformation(true, now);
            if (info.status == CSWaitInformation::Status::Delivered
                && info.deliveryMs > _chargingSchedule.last())
            {
                _chargingSchedule.request(Schedule::Information, info.deliveryMs);
            }
        }
        if (_deferred)
        {
            // 次の分岐または期限は通常の判断間隔より優先する。
            // A pending turn or deadline cannot wait for the ordinary interval.
            if (front == _deferred->point || now >= _deferred->deadlineMs)
            {
                _chargingSchedule.request(Schedule::Deferred,
                    std::min<std::uint64_t>(now, _deferred->deadlineMs));
                lastChance = true;
            }
        }
        else if (canReceiveWaitingInfo() && (!period || !gv.getFlag("FLAG_GATE_CS_RESELECTION")))
        {
            _chargingSchedule.request(Schedule::Ordinary, now);
        }
        if (station && !station->availableForCharging())
        {
            _chargingSchedule.request(Schedule::Closed, now);
        }
        else if (_deferred
            ? !_canKeepPlan(_deferred->plan.route,
                _globalRoute.lastPassedIntersectionIndex() - _deferred->initialPosition,
                target, rear, front, nullptr, _deferred->plan.visit.quantity.enabled
                    ? _deferred->plan.visit.quantity.targetJ : -1)
            : !canKeepChargingRoute(rear, front))
        {
            _chargingSchedule.request(Schedule::Infeasible, now);
        }
    }
    const auto due = _chargingSchedule.take(now, lastChance ? 0 : minimum);
    if (due.reasons && gv.getFlag("FLAG_VERBOSE"))
    {
        cout << "CS decision veh " << id() << " requested_ms=" << due.requested
             << " executed_ms=" << now << " reasons=" << due.reasons << endl;
    }
    return due.reasons != 0;
}

//======================================================================
// 選択結果と経路確定は別イベント。入庫や給電は訪問記録で検証する。
// Selection and commitment are distinct. Use visits to measure actual admission.
namespace
{
    void logAction(const VehicleEV& ev, const char* event, const charging_action::Plan& action)
    {
        std::ostringstream line;
        line << "charging action " << event << " veh=" << ev.id()
             << " time_ms=" << AppMates::getTimeManager().time()
             << " kind=" << (action.active ? action.name() : "failed")
             << " station=" << (action.station.empty() ? "-" : action.station)
             << " yen=" << action.costYen << '\n';
        cout << line.str();
    }
}

void VehicleEV::priceChargingActions(ChargingCandidates& candidates) const
{
    using charging_choice::Kind;
    const auto& gv = AppMates::getGVManager();
    const charging_action::Rates rates {
        gv.getNumeric("EV_ACTION_YEN_PER_SECOND"),
        gv.getNumeric("EV_ACTION_SHORTFALL_YEN_PER_KWH"),
        gv.getNumeric("EV_ACTION_ACTIVITY_SECONDS")
    };
    const auto targetJ = static_cast<const VehicleEVBodyProperty*>(_body.get())
        ->energyAtSOC(gv.getNumeric("EV_ACTION_TERMINAL_SOC"));
    const auto* goal = _globalRoute.goal();
    double baseMs = AppMates::getTimeManager().time();
    for (const auto& plan : candidates.plans)
        if (plan.target == goal && plan.valid() && plan.energyChecked)
            baseMs = plan.terminalTimeMs;

    ChargingCandidates priced;
    for (std::size_t i = 0; i < candidates.plans.size(); ++i)
    {
        const auto& trial = candidates.plans[i];
        if (!trial.valid() || !trial.energyChecked) continue;
        const bool fast = trial.target != goal;
        const auto* cs = dynamic_cast<const CSNodeBase*>(trial.target);
        const auto& visit = trial.visit;
        const bool service = cs && visit.approach && visit.departureJ > visit.arrivalJ
            && visit.serviceSeconds > 0 && std::isfinite(visit.serviceSeconds)
            && std::isfinite(visit.wait.seconds) && cs->availableForCharging();
        if (fast && !service) continue;

        // 走行予測には途中の待ちと給電が既に含まれる。終点では未加算。
        // In-route service and waiting are already in the terminal clock.
        const double seconds = (trial.terminalTimeMs - baseMs) / 1000.;
        auto add = [&](Kind kind, const std::string& station, double price,
                       const ev_external::Plan* continuation = nullptr) {
            if (!std::isfinite(price) || price >= MAX_COST) return;
            const auto index = priced.plans.size();
            priced.plans.push_back(trial);
            priced.costs.push_back(candidates.costs[i]);
            auto& action = priced.plans.back().action;
            action.active = true;
            action.kind = kind;
            action.station = station;
            action.costYen = price;
            if (fast && continuation) action.continuation = continuation->key();
            priced.options.push_back({kind, station, price, index});
        };
        // 量別料金と一回料金を重ねない。域外の料金は下の各行程から得る。
        // Use the metered price instead of a flat fee. Price each external leg once.
        const auto& quantity = visit.quantity;
        const double localYen = !fast ? 0 : quantity.enabled
            ? quantity.paymentYen : cs->priceForRouting();
        if (trial.external.boundary)
        {
            // 境界の先の一行程を必須にする。未設定を無料・無充電とみなさない。
            // At a boundary require a complete continuation, even for no charge.
            for (const auto& next : trial.external.plans)
            {
                if (!next.feasible()) continue;
                const auto kind = fast ? Kind::Fast
                    : (next.station.empty() ? Kind::Direct : Kind::External);
                add(kind, fast ? trial.target->id() : next.station,
                    rates.total(localYen, seconds, 0, next.costYen,
                                next.travelSeconds + next.waitSeconds + next.serviceSeconds,
                                next.shortfallJ), &next);
            }
            if (!trial.external.feasible())
                cout << "rejected continuation veh=" << id() << " reason="
                     << trial.external.reason() << endl;
            continue;
        }

        add(fast ? Kind::Fast : Kind::Direct, fast ? trial.target->id() : "",
            rates.total(localYen, seconds, 0, quantity.laterPaymentYen, quantity.laterSeconds,
                        std::max(0., targetJ - trial.terminalEnergyJ - quantity.laterJ)));
        if (!fast && service && (!_recoveringAdmission || cs->hasAdmissionSpace()))
            add(Kind::Destination, goal->id(),
                rates.total(cs->priceForRouting(), seconds + visit.wait.seconds,
                            visit.serviceSeconds, 0, 0, std::max(0., targetJ - visit.departureJ)));
    }
    // 1施設につき最小費用の1案。経路や補給量の重複で票を増やさない。
    // Keep one least-cost plan per action before truncation or switching checks.
    priced.options = charging_choice::finalists(priced.options, priced.options.size());
    candidates = std::move(priced);
}

const std::string* VehicleEV::departureContinuation() const
{
    // 入庫を省いた即時出庫では訪問履歴がない。構内の位置で判別する。
    // A skipped admission has no visit record. Identify departure by the station lane.
    return !_committedAction.continuation.empty() && !_location.section()
        && _location.lane() && dynamic_cast<const CSNodeFast*>(_location.intersection())
        ? &_committedAction.continuation : nullptr;
}

bool VehicleEV::commitChargingRoute(const ChargingRouteTrial& trial)
{
    if (!trial.valid() || !trial.target || !trial.route.isValid()
        || !std::isfinite(trial.route.cost()))
    {
        return false;
    }
    // 流出処理中は intersection、単路走行中は prevIntersection が起点。
    // Use the intersection during exit and the previous one while on the section.
    const auto* rear = _location.intersection()
        ? _location.intersection() : _location.prevIntersection();
    // CS出庫前は構内車線から流出方向を求める。
    // Before departure the station lane fixes the outgoing direction.
    const auto* outgoing = _location.section();
    const bool departing = !outgoing && rear && rear == _location.intersection()
        && dynamic_cast<const CSNodeFast*>(rear) && _location.lane()
        && (trial.target == _globalRoute.goal() || _recoveringAdmission);
    if (departing)
    {
        outgoing = rear->nextSection(_location.lane());
    }
    const auto& path = trial.route.intersections();
    if (!rear || !outgoing || path.size() < 2 || path.front() != rear
        || path[1] != outgoing->anotherIntersection(rear)
        || path.back() != _globalRoute.goal() || trial.gates.size() < 2
        || trial.gates != _globalRoute.gatesForChargingStop(path[1], trial.target))
    {
        return false;
    }
    // 充電先と必須訪問の順序を検証する。ゲート先頭は探索起点。
    // Check the stop and mandatory visits in order. Gate zero is the anchor.
    auto step = path.begin() + 1;
    for (auto gate = trial.gates.begin() + 1; gate != trial.gates.end(); ++gate)
    {
        step = std::find(step, path.end(), *gate);
        if (step == path.end())
        {
            return false;
        }
        ++step;
    }

    const Section* failure = nullptr;
    const auto& plan = trial.visit.quantity;
    if (plan.enabled && (!plan.feasible || !(plan.requestJ > 0))) return false;
    if (_checkRouteEnergy(trial.route, 0, trial.target, trial.gates, failure, nullptr,
                          plan.enabled ? plan.targetJ : -1)
        != ChargingRouteTrial::Status::Valid)
    {
        return false;
    }
    // 経路の再探索や確率の再抽選は行わない。車線選択は postact で1回行う。
    // Install the tested path without another search or draw. postact updates lanes.
    _globalRoute.replaceRemainingRoute(trial.route);
    _deferred.reset();
    if (trial.target == _globalRoute.goal()) _chargingSchedule = {};
    const bool chargedDeparture = departing && !_recoveringAdmission;
    if (!chargedDeparture && trial.target != targetCS())
    {
        _targetSinceMs = AppMates::getTimeManager().time();
    }
    _committedAction = trial.action;
    if (trial.action.active)
        logAction(*this, _recoveringAdmission ? "redirected" : "committed", trial.action);
    setTargetCS(chargedDeparture ? nullptr : const_cast<Intersection*>(trial.target));
    _quantity = plan;
    return true;
}

//======================================================================
void VehicleEV::recoverAdmission(const Intersection* station, CSSearchStrategyFnPtr strategy)
{
    const auto now = AppMates::getTimeManager().time();
    const auto* from = _location.prevIntersection();
    auto record = [&](const char* kind, const Intersection* target, const char* reason) {
        if (auto* observation = routeObservation())
            observation->events.push_back({now, kind, from, station, target, reason});
    };
    record("admission_refused", nullptr, "full");
    _committedAction = {};
    if (station == _globalRoute.goal())
    {
        // 終点到着は有効。充電実績は残さない。
        // The destination was reached without a charging visit.
        record("admission_recovery", station, "direct");
        return;
    }

    // 無許可の通過や転向はしない。入口拒否時には流出車線がない場合もある。
    // A passage ban can leave no exit. Do not bypass turn restrictions either.
    const auto* exit = _location.intersection() == station && _location.lane()
        ? station->nextSection(_location.lane()) : nullptr;
    const auto* front = exit ? exit->anotherIntersection(station) : nullptr;
    if (front && !exit->entryRestriction(from, station, *_body->type()))
    {
        if (!_refusedStations) _refusedStations.reset(new StationHistory);
        _refusedStations->push_back(station);
        _recoveringAdmission = true;
        _chargingSchedule.request(ChargingDecisionSchedule::Infeasible, now);
        _chargingSchedule.take(now, 0);
        // 残量と必須ゲートを再検証する。保持・先送り・現経路への暗黙の復帰はしない。
        // Check energy and mandatory gates. No retention, deferral or implicit fallback.
        const auto trial = selectChargingRoute(strategy, station, front);
        const bool committed = commitChargingRoute(trial);
        _recoveringAdmission = false;
        if (committed)
        {
            const char* outcome = trial.action.active
                    && trial.action.kind == charging_choice::Kind::External ? "external"
                : trial.target == _globalRoute.goal() ? "direct" : "diverted";
            record("admission_recovery", trial.target, outcome);
            return;
        }
    }

    record("admission_recovery", nullptr, "no_alternative");
    VehicleEVActor::reportChargingFailure(this, "cs_full_no_alternative", exit, !strictRouting());
    if (strictRouting())
    {
        stopRouting(from, station, front, "cs_full_no_alternative");
        return;
    }
    _recordRoutingFailure(from, station, front, "cs_full_no_alternative");
    const_cast<RoadMap*>(_location.roadMap())->queueInfeasibleTrip(this);
}

//======================================================================
void VehicleEV::recordFastStationArrival(const Intersection* station)
{
    if (strictRouting()) return;
    if (!_reachedFastStations) _reachedFastStations.reset(new StationHistory);
    auto& reached = *_reachedFastStations;
    if (std::find(reached.begin(), reached.end(), station) == reached.end())
        reached.push_back(station);
}

// 現経路の接続・規制を確認した後だけ呼ぶ。選択済みの流出単路から先は、
// 分岐も折返しもない場合だけ、通過済みCSに戻れないと確定できる。
// Called after validating the active path. Require a single continuation to a
// terminal OD with no branch, service opportunity or U-turn beyond the chosen exit.
bool VehicleEV::_onFinalCorridor() const
{
    const auto& path = _globalRoute.route().intersections();
    if (typeid(*path.back()) != typeid(ODNode) || path.back()->numNexts() != 1
        || _globalRoute.lastPassedGateIndex() + 2 != static_cast<int>(_globalRoute.gates().size()))
        return false;
    for (size_t i = _globalRoute.lastPassedIntersectionIndex() + 1; i + 1 < path.size(); ++i)
    {
        if (path[i]->numNexts() != 2 || dynamic_cast<const ODNode*>(path[i])
            || path[i]->hasValidPath(path[i - 1], path[i - 1]))
            return false;
    }
    return true;
}

//======================================================================
// 旧経路と実際の進入位置が一致し、流出方向だけが異なることを確認する。
// Require a known incoming movement and a legal exit different from the plan.
bool VehicleEV::_missedChargingTurn(const Intersection* rear, const Intersection* front) const
{
    const auto& route = _globalRoute.route();
    const auto& path = route.intersections();
    const int pos = _globalRoute.lastPassedIntersectionIndex();
    const auto* from = _location.prevIntersection();
    const auto* section = _location.section();
    return rear && front && from && section && _location.intersection() == rear
        && section == rear->nextSection(front) && route.isValid() && pos > 0
        && static_cast<size_t>(pos) + 1 < path.size() && path.back() == _globalRoute.goal()
        && path[pos - 1] == from && path[pos] == rear && path[pos + 1] != front
        && path[pos + 1] && rear->nextSection(path[pos + 1])
        && rear->hasValidPath(from, front) && !section->entryRestriction(from, rear, *_body->type());
}

//======================================================================
Intersection* VehicleEV::searchCS(CSSearchStrategyFnPtr callback)
{
    const auto* rear = _location.intersection();
    const auto* front = _location.section()->anotherIntersection(rear);
    return const_cast<Intersection*>(selectChargingRoute(callback, rear, front).target);
}

//======================================================================
VehicleEV::ChargingRouteTrial VehicleEV::selectChargingRoute(
    CSSearchStrategyFnPtr callback, const Intersection* rear, const Intersection* front,
    ChargingCandidates* evaluated)
{
    const auto& gv = AppMates::getGVManager();
    const bool scored = callback && callback != &VehicleEV::evalByRandom;
    const bool actions = scored && gv.getFlag("FLAG_COMPARE_CHARGING_ACTIONS");
    const bool logit = scored && gv.getString("CS_SELECTION_RULE") == "TOP_K_LOGIT";
    const bool keep = scored && targetCS() && gv.getFlag("FLAG_KEEP_CHARGING_TARGET");
    const bool bound = scored && targetCS() && targetCS() != _globalRoute.goal();
    const double gain = bound ? gv.getNumeric("CS_SWITCH_MIN_GAIN") : 0;
    const auto interval = bound
        ? static_cast<ulint>(gv.getNumeric("CS_SWITCH_MIN_INTERVAL_MS")) : 0;
    const bool compare = gain > 0 || interval > 0;
    ChargingCandidates local;
    if (!evaluated && (logit || keep || compare || actions)) evaluated = &local;
    if (evaluated) *evaluated = ChargingCandidates();
    ChargingRouteTrial best;
    if (!callback)
    {
        best.canKeepCurrent = canKeepChargingRoute(rear, front, &best);
        return best;
    }
    const auto& stations = _location.roadMap()->csNodesFast();
    std::vector<const Intersection*> candidates(stations.begin(), stations.end());
    if ((_recoveringAdmission || callback != &VehicleEV::evalByRandom)
        && std::find(candidates.begin(), candidates.end(), _globalRoute.goal()) == candidates.end())
    {
        candidates.push_back(_globalRoute.goal());
    }
    if (evaluated)
    {
        evaluated->plans.reserve(candidates.size());
        evaluated->costs.reserve(candidates.size());
        evaluated->options.reserve(candidates.size());
    }

    // 道路の確率条件と候補選択の乱数を分ける。経路のない候補は抽選しない。
    // Sample road availability separately. Reject infeasible plans before scoring.
    RandomNumberGenerator samples;
    samples.setEngine(new auto(_rng.engine()));
    auto& manager = AppMates::getRouterManager();
    RouterBase* router = manager.assignRouter();
    double bestCost = MAX_COST;
    using Status = ChargingRouteTrial::Status;
    using Scope = ChargingRouteTrial::Alternatives;
    bool energyOnly = true;
    bool exhaustedShortfalls = true;
    const Section* directShortfall = nullptr;
    // 通過できない行き止まりの急速CSでは、他候補へ抜けられない。
    // A committed dead-end stop can bar every through route to another target.
    const auto* stop = front == targetCS() && front != _globalRoute.goal()
        ? dynamic_cast<const CSNodeFast*>(front) : nullptr;
    bool blockedAlternatives = scored && !strictRouting() && !_deferred && stop
        && stop->deadend() && !stop->allowsPassage() && stop->availableForCharging();
    const Section* stopShortfall = nullptr;
    bool unreachableStops = !strictRouting() && !_deferred
        && (!targetCS() || targetCS() == _globalRoute.goal());
    bool onlyPastStops = bool(_reachedFastStations);
    best.status = Status::Unavailable;
    // 同一車両・時点・重み・進入単路の候補間でのみ共有する。
    // Same vehicle, instant, weights and incoming section for this decision only.
    TrialArrivalBatch arrivals;
    bool share = stations.size() > 1 && _preferredNetworkRank == 1
        && callback != &VehicleEV::evalByRandom;
#ifdef EMATES_CS_BENCHMARK
    if (cs_benchmark::counters && !cs_benchmark::counters->shareArrivals) share = false;
#endif
    for (const auto* cs : candidates)
    {
        if (_refusedStations && cs != _globalRoute.goal())
        {
            // 直後は拒否元と満車施設を除外。後の判断では空きを確認して再試行できる。
            // Exclude the refusing site and other full sites now. A later vacancy
            // permits another attempt, subject to the same atomic admission check.
            auto& refused = *_refusedStations;
            auto prior = std::find(refused.begin(), refused.end(), cs);
            if (_recoveringAdmission && cs == rear) continue;
            if ((_recoveringAdmission || prior != refused.end())
                && !static_cast<const CSNodeFast*>(cs)->hasAdmissionSpace()) continue;
            if (prior != refused.end()) refused.erase(prior);
        }
        auto trial = _trialChargingRoute(
            router, samples, rear, front, cs,
            share && cs != _globalRoute.goal() ? &arrivals : nullptr);
        CSCost costs(MAX_COST);
        if (!trial.valid())
        {
            if (!best.valid() && (trial.alternatives == Scope::Incomplete
                                  || best.alternatives == Scope::NotTried))
            {
                best.alternatives = trial.alternatives;
            }
            // 他の候補の電力量不足で予測欠損や経路異常を上書きしない。
            // Preserve the first non-energy rejection if no candidate succeeds.
            if (!best.valid() && energyOnly)
            {
                best.status = trial.status;
                best.failedSection = trial.failedSection;
            }
#ifdef EMATES_CS_BENCHMARK
            const auto rejected = cs_benchmark::Clock::now();
#endif
            cout << "rejected CS veh " << id() << " CS " << cs->id()
                 << " reason=" << trial.reason() << " remaining_j=" << batteryRemain()
                 << " section=" << (trial.failedSection ? trial.failedSection->id() : "-")
                 << " reserve_j=" << routingReserveJ() << endl;
#ifdef EMATES_CS_BENCHMARK
            if (cs_benchmark::counters)
                cs_benchmark::counters->loggingNs += cs_benchmark::elapsedNs(rejected);
#endif
        }
        else if (callback == &VehicleEV::evalByRandom || callback == &VehicleEV::evalByEuclid)
        {
            costs = (this->*callback)(router, rear, front, cs);
        }
        else
        {
            const auto strategy = callback == &VehicleEV::evalByCost ? CostStrategy::COST
                : callback == &VehicleEV::evalBySumCost ? CostStrategy::SUM_COST
                                                       : CostStrategy::WAITING_SUM_COST;
            costs = _scoreTrial(trial, strategy);
        }
        const double cost = costs.total();
#ifdef EMATES_CS_BENCHMARK
        const auto logging = cs_benchmark::Clock::now();
#endif
        cout << "search CS"
            << " veh " << id() << " CS " << cs->id()
            << " cost " << cost
            << " (Route " << costs.route
            << " ChgTime " << costs.chargeTime
            << " Yen " << costs.yen
            << " Wait " << costs.waiting
            << ") ChargeSeconds " << costs.chargeSeconds
            << " WaitCost " << costs.waitCost
            << " Road " << costs.roadCost()
            << " PassCost " << costs.passCost()
            << " PassCount " << costs.passCount << endl;
#ifdef EMATES_CS_BENCHMARK
        if (cs_benchmark::counters)
        {
            cs_benchmark::counters->loggingNs += cs_benchmark::elapsedNs(logging);
        }
#endif
        if (cost < bestCost)
        {
            bestCost = cost;
            best = trial;
        }
        const bool shortfall = trial.status == Status::BatteryInfeasible && trial.failedSection;
        energyOnly = energyOnly && shortfall;
        const bool exhausted = shortfall && trial.roadFound && trial.energyChecked
            && trial.alternatives == Scope::Exhausted;
        exhaustedShortfalls = exhaustedShortfalls && exhausted;
        if (blockedAlternatives)
        {
            if (cs == stop)
            {
                if (exhausted && trial.failedSection == _location.section()
                    && trial.failedSection == rear->nextSection(front))
                    stopShortfall = trial.failedSection;
            }
            else
            {
                blockedAlternatives = trial.status == Status::NoRoute && !trial.roadFound;
            }
        }
        if (cs == _globalRoute.goal())
        {
            if (exhausted) directShortfall = trial.failedSection;
        }
        else if (unreachableStops)
        {
            unreachableStops = trial.status == Status::NoRoute && !trial.roadFound;
            if (unreachableStops && onlyPastStops)
            {
                const auto& reached = *_reachedFastStations;
                onlyPastStops = std::find(reached.begin(), reached.end(), cs) != reached.end();
            }
        }
        if (evaluated) evaluated->add(cs, _globalRoute.goal(), std::move(trial), costs);
    }
    manager.releaseRouter(router);
    if (evaluated) evaluated->compareRoadCosts(_globalRoute.goal());
    // 最終単路に入った後、単一接続の終点から任意のCSへは戻れない。
    // A terminal OD or normal station leaves no detour on the committed last leg.
    const bool lastLeg = directShortfall && front == _globalRoute.goal()
        && front->numNexts() == 1 && (typeid(*front) == typeid(ODNode)
                                     || dynamic_cast<const CSNodeNormal*>(front))
        && _globalRoute.lastPassedGateIndex() + 2 == static_cast<int>(_globalRoute.gates().size())
        && _globalRoute.lastPassedIntersectionIndex() + 2
            == static_cast<int>(_globalRoute.route().intersections().size())
        && directShortfall == rear->nextSection(front) && _location.section() == directShortfall;
    const bool checkTerminal = unreachableStops && directShortfall && (onlyPastStops || lastLeg);
    if (actions)
    {
        priceChargingActions(*evaluated);
        bestCost = MAX_COST;
        // 物理的に全案が不足なら下で現経路も検査する。料金・域外の棄却は区別する。
        // Check the live route below on energy failures, never on pricing or external rejection.
        if (evaluated->options.empty() && !energyOnly && !checkTerminal
            && !(blockedAlternatives && stopShortfall))
        {
            if (best.valid()) best.status = Status::Unavailable;
            logAction(*this, _recoveringAdmission ? "reconsidered" : "selected", {});
            return best;
        }
        for (const auto& option : evaluated->options)
        {
            if (option.cost >= bestCost) continue;
            bestCost = option.cost;
            best = evaluated->plans[option.index];
        }
    }
    if (keep || logit || compare)
    {
        const charging_choice::Option* pick = nullptr;
        const charging_choice::Option* current = nullptr;
        // 再評価後も到達可能なら、順位にかかわらず目標を保持する。
        // Retain a still-feasible commitment even if it fell outside the new top k.
        if (keep || compare)
        {
            for (const auto& option : evaluated->options)
                if (evaluated->plans[option.index].target == targetCS()
                    && (!actions || (_committedAction.kind == option.kind
                                     && _committedAction.station == option.id)))
                {
                    current = &option;
                    break;
                }
        }
        // 現目標も今回の実行可能候補である場合だけ保持する。
        // An unavailable or unreachable target bypasses both retention rules.
        if (current && (keep || !ChargingDecisionSchedule::elapsed(
                AppMates::getTimeManager().time(), _targetSinceMs, interval)))
        {
            pick = current;
        }
        charging_choice::Options choices;
        if (!pick && logit && !evaluated->options.empty())
        {
            const auto k = static_cast<std::size_t>(gv.getNumeric("CS_LOGIT_K"));
            choices = charging_choice::finalists(evaluated->options, k);
            pick = charging_choice::draw(
                choices, k, gv.getNumeric("CS_LOGIT_TEMPERATURE"),
                [this]() { return std::generate_canonical<double, 32>(_choiceEngine); });
        }
        // 同一時点の一般化費用で判定する。抽選結果を棄却しても引き直さない。
        // Compare current scores. A rejected logit proposal gets no second draw.
        if (current && gain > 0 && current->cost - (pick ? pick->cost : bestCost) < gain)
        {
            pick = current;
        }
        if (pick)
        {
            best = evaluated->plans[pick->index];
            bestCost = pick->cost;
        }
    }
    if (!best.valid())
    {
        // 現経路の接続・規制による棄却を電力量不足と混同しない。
        // Start fresh so an invalid or prohibited path cannot inherit a
        // candidate's battery verdict. RANDOM can have no station candidates.
        ChargingRouteTrial current;
        best.canKeepCurrent = canKeepChargingRoute(rear, front, &current);
        if (!best.canKeepCurrent)
        {
            // 直行と現経路の不足を別々に確認し、経路なしだけで電力量不足としない。
            // NoRoute on its own is never evidence of insufficient energy.
            if (blockedAlternatives && stopShortfall
                && current.status == Status::BatteryInfeasible
                && current.failedSection == stopShortfall)
            {
                energyOnly = true;
                best.alternatives = Scope::Exhausted;
            }
            if (!energyOnly && checkTerminal
                && current.status == Status::BatteryInfeasible && current.failedSection
                && ((lastLeg && current.failedSection == directShortfall)
                    || (onlyPastStops && _onFinalCorridor())))
            {
                energyOnly = true;
            }
            // 逸脱前の経路は再利用不可。実流出先での全探索結果を保持する。
            // A stale plan cannot override exhaustive trials from the actual exit.
            if (!strictRouting() && !_deferred && exhaustedShortfalls && directShortfall
                && current.status == Status::InvalidInput && _missedChargingTurn(rear, front))
            {
                current.status = Status::BatteryInfeasible;
                current.failedSection = directShortfall;
            }
            if (energyOnly || (current.status != Status::InvalidInput
                               && current.status != Status::BatteryInfeasible))
            {
                best.status = current.status;
                best.failedSection = current.failedSection;
            }
            best.energyOnlyFailure = energyOnly && current.status == Status::BatteryInfeasible
                                     && current.failedSection;
        }
    }
#ifdef EMATES_CS_BENCHMARK
    cs_benchmark::roadDraws = samples.numCalled();
    const auto selected = cs_benchmark::Clock::now();
#endif
    if (actions) logAction(*this, _recoveringAdmission ? "reconsidered" : "selected", best.action);
    cout << "selected CS Veh: " << id()
        << " CS: " << (best.target ? best.target->id() : "nullpt")
        << " Cost: " << bestCost << endl;
#ifdef EMATES_CS_BENCHMARK
    if (cs_benchmark::counters)
        cs_benchmark::counters->loggingNs += cs_benchmark::elapsedNs(selected);
#endif
    best.decisionCost = bestCost;
    return best;
}

//======================================================================
void VehicleEV::retireInfeasibleTrip(
    const Intersection* rear, const Intersection* front, const ChargingRouteTrial& trial)
{
    assert(!strictRouting() && trial.energyOnlyFailure && !trial.canKeepCurrent);
    _recordRoutingFailure(rear, nullptr, front, trial.reason());
    const_cast<RoadMap*>(_location.roadMap())->queueInfeasibleTrip(this);
}

//======================================================================
void VehicleEV::_prepareRouter(RouterBase* router)
{
    // 属性を設定
    // Set attributes
    router->setId(_id);
    router->setVehicleType(_body->type());
    router->setWeights(_routingParams);
    RouterAStarHierarchy* routerAStarHierarchy = dynamic_cast<RouterAStarHierarchy*>(router);
    if (routerAStarHierarchy)
    {
        routerAStarHierarchy->setPreferredNetworkRank(_preferredNetworkRank);
    }
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByRandom(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    return CSCost(randomNumberGenerator()->uniform());
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByEuclid(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    return CSCost(_location.position().distance(target->center()));
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByCost(
    RouterBase* router, const Intersection* rear, const Intersection* front,
    const Intersection* target)
{
    return _routeCost(router, rear, front, target, CostStrategy::COST);
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalBySumCost(
    RouterBase* router, const Intersection* rear, const Intersection* front,
    const Intersection* target)
{
    return _routeCost(router, rear, front, target, CostStrategy::SUM_COST);
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByWaitingTimeSumCost(
    RouterBase* router, const Intersection* rear, const Intersection* front,
    const Intersection* target)
{
    return _routeCost(router, rear, front, target, CostStrategy::WAITING_SUM_COST);
}

//======================================================================
VehicleEV::CSCost VehicleEV::_routeCost(
    RouterBase* router, const Intersection* rear, const Intersection* front,
    const Intersection* target, CostStrategy strategy)
{
    RandomNumberGenerator samples;
    samples.setEngine(new auto(_rng.engine()));
    const auto trial = _trialChargingRoute(router, samples, rear, front, target);
    if (!trial.valid())
    {
        return CSCost(MAX_COST);
    }
    return _scoreTrial(trial, strategy);
}

//======================================================================
VehicleEV::CSCost VehicleEV::_scoreTrial(const ChargingRouteTrial& trial, CostStrategy strategy)
{
    const bool prefix = strategy == CostStrategy::COST;
    auto cost = _costWithCharging(prefix ? trial.costToTarget : trial.route.cost(),
                                  trial.target, strategy,
                                  trial.visit.approach ? &trial.visit : nullptr);
    cost.passCount = prefix ? trial.passesToTarget : trial.passesToGoal;
    cost.passage = prefix ? trial.passCostToTarget : trial.passCostToGoal;
    return cost;
}

//======================================================================
VehicleEV::CSCost VehicleEV::_costWithCharging(
    double routeCost, const Intersection* target, CostStrategy strategy,
    const ChargingRouteTrial::Visit* visit)
{
    if (!std::isfinite(routeCost) || routeCost >= MAX_COST)
    {
        return CSCost(MAX_COST);
    }

    const auto* cs = dynamic_cast<const CSNodeBase*>(target);
    if (!cs)
    {
        // 通過は経路に含まれる。通常の目的地への到着には加算しない。
        // The route already includes passes. An ordinary arrival adds nothing.
        return CSCost(routeCost);
    }

    // 目標到達済みでも休止中の施設では給電できない。
    // A zero duration at the target does not imply an available port.
    if (!cs->availableForCharging())
    {
        return CSCost(MAX_COST);
    }

    // 待ち時間は評価する戦略だけが読み、重み付け前に利用可否を確認する。
    // Only the waiting strategy reads the wait. Check it before weighting.
    CSCost cost(routeCost);
    // 互換設定では現在の残量を維持。到着時評価なら後続走行と同じ予測を使う。
    // Arrival scoring reuses the onward forecast. Keep current energy by default.
    const bool quantity = visit && visit->quantity.enabled;
    cost.chargeSeconds = visit && (quantity || AppMates::getGVManager().getFlag("FLAG_SCORE_CS_AT_ARRIVAL"))
        ? visit->serviceSeconds : cs->chargingTimeForRouting(this);
    if (strategy == CostStrategy::WAITING_SUM_COST)
    {
        const auto report = visit ? visit->wait : cs->waitingInformation(
            canReceiveWaitingInfo(), AppMates::getTimeManager().time());
        cost.waiting = report.seconds;
    }
    if (!std::isfinite(cost.chargeSeconds) || !std::isfinite(cost.waiting))
    {
        return CSCost(MAX_COST);
    }

    // 走行時間は経路費用に含まれる。給電と待ちは個別に換算する [cost/s]。
    // Road time is already in routeCost. Weight service and wait independently [cost/s].
    cost.chargeTime = cost.chargeSeconds * _routingParams[toUnderlying(RoutingParamIndex::CS_TIME)];
    cost.waitCost = cost.waiting * _routingParams[toUnderlying(RoutingParamIndex::CS_WAIT_TIME)];
    // 価格は設定元の単位のまま1回だけ評価する。
    // Apply the price weight once, without multiplying by energy or time.
    cost.tariff = quantity ? visit->quantity.pricePerKWh : cs->priceForRouting();
    const double fees = quantity ? visit->quantity.paymentYen + visit->quantity.laterPaymentYen
                                 : cost.tariff;
    cost.yen = fees * _routingParams[toUnderlying(RoutingParamIndex::CS_YEN)];
    if (!std::isfinite(cost.chargeTime) || !std::isfinite(cost.waitCost)
        || !std::isfinite(cost.yen))
    {
        return CSCost(MAX_COST);
    }
    return cost;
}

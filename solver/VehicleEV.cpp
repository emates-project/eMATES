/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeBase.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVActor.hpp"
#include "VehicleEVBodyProperty.hpp"
#include "RouterAStarHierarchy.hpp"
#include "AppMates.hpp"
#include <AmuConverter.hpp>
#include <algorithm>
#include <cmath>

using std::cout;
using std::endl;
using namespace amu::converter;

//==================================================
VehicleEV::VehicleEV()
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
        setStartChargingTime(AppMates::getTimeManager().time());

        // 直後のperceiveを抑制するためにsleepにする
        _behavior.setSleepDuration(AppMates::getTimeManager().unit());
    }
    _isChargingInCS = state;
    _swapTime = 1;
}

//====================================================================
double VehicleEV::SOC()
{
    VehicleEVBodyProperty* body = static_cast<VehicleEVBodyProperty*>(_body.get());
    double soc = _batteryRemain / body->batteryCapacityWs();
    if (soc > 1)
    {
        _batteryRemain = body->batteryCapacityWs();
        soc = 1;
    }
    else if (soc < 0)
    {
        _batteryRemain = 0;
        soc = 0;
    }
    return soc;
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
    _batteryRemain = static_cast<VehicleEVBodyProperty*>(_body.get())->batteryCapacityWs() * _initialSOC;
}

//======================================================================
double VehicleEV::BC(){
    return -1.0 * SOC() + 2.0;
}

//======================================================================
double VehicleEV::regenerativeRate() const
{
    assert(_behavior.velocity() >= 0);

    return exp(-1.0 * 0.0411/fabs(_behavior.accel()));
}

//======================================================================
double VehicleEV::CSCost::total() const
{
    // 秒数は加算せず、重み付け後の各項だけを1回ずつ加える。
    // Sum only the weighted terms, once each. Keep raw seconds for reporting.
    const double sum = route + chargeTime + yen + waitCost;
    return route < MAX_COST && std::isfinite(sum) && sum < MAX_COST ? sum : MAX_COST;
}

//======================================================================
Intersection* VehicleEV::searchCS(CSSearchStrategyFnPtr callback)
{
    // 探索対象CSの集合
    std::vector<CSNodeBase*> csNodes = _location.roadMap()->csNodesFast();
    std::vector<Intersection*> candidates(csNodes.begin(), csNodes.end());

    // 目的地直行も考慮する（ランダム戦略以外）
    if (callback != &VehicleEV::evalByRandom){
        Intersection* destination = const_cast<Intersection*>(_globalRoute.goal());
        candidates.push_back(destination);
    }

    const Intersection* rear = _location.intersection();
    const Intersection* front = _location.section()->anotherIntersection(rear);

    // 経路選択器を取得
    // Get router
    RouterBase* router = AppMates::getRouterManager().assignRouter();

    // 現在地からのGV最小のCSを選択
    double bestCost = MAX_COST;
    Intersection* bestCS = nullptr;
    for(Intersection* cs : candidates)
    {
        // 各CSの評価値はコールバックで計算
        // この中でrouter->search()が呼ばれるため、routerの内部状態はリセットされる
        const CSCost costs = (this->*callback)(router, rear, front, cs);
        const double cost = costs.total();
        cout << "search CS"
            << " veh " << id() << " CS " << cs->id()
            << " cost " << cost
            << " (Route " << costs.route
            << " ChgTime " << costs.chargeTime
            << " Yen " << costs.yen
            << " Wait " << costs.waiting
            << ") ChargeSeconds " << costs.chargeSeconds
            << " WaitCost " << costs.waitCost << endl;
        if (bestCost > cost)
        {
            bestCost = cost;
            bestCS = cs;
        }
    }

    // 経路選択器を返却
    // Return path router
    AppMates::getRouterManager().releaseRouter(router);

    cout << "selected CS Veh: " << id()
        << " CS: " << (bestCS ? bestCS->id() : "nullpt")
        << " Cost: " << bestCost << endl;
    return bestCS;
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
    router->setRandomNumberGenerator(&_rng);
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
    // COST は候補まで、合計費用は必須経由地を含めて目的地まで評価する。
    // COST ends at the candidate. Sum strategies retain all mandatory stops.
    auto gates = _globalRoute.gatesForChargingStop(front, target);
    if (gates.size() < 2)
    {
        return CSCost(MAX_COST);
    }
    if (strategy == CostStrategy::COST && target != _globalRoute.goal())
    {
        // 目前の候補でも探索器には起点と終点の両方を渡す。
        // The router needs both endpoints even for the current approach.
        const auto stop = std::find(gates.begin(), gates.end(), target);
        if (stop == gates.end())
        {
            return CSCost(MAX_COST);
        }
        gates.erase(stop + 1, gates.end());
        if (target == front)
        {
            gates.push_back(target);
        }
    }
    _prepareRouter(router);
    const Route route = router->search(rear, front, gates);
    if (!route.isValid())
    {
        return CSCost(MAX_COST);
    }
    return _costWithCharging(route.cost(), target, strategy);
}

//======================================================================
VehicleEV::CSCost VehicleEV::_costWithCharging(
    double routeCost, const Intersection* target, CostStrategy strategy)
{
    if (!std::isfinite(routeCost) || routeCost >= MAX_COST)
    {
        return CSCost(MAX_COST);
    }

    const auto* cs = dynamic_cast<const CSNodeBase*>(target);
    if (!cs)
    {
        // 非CSへの直行は既存の固定加算 [cost] のみ。普通CS終点は充電を評価する。
        // Keep the fixed penalty for a direct non-CS trip. A normal CS can serve the EV.
        return CSCost(routeCost + CS_ENTRY_PENALTY);
    }

    // 目標到達済みでも休止中の施設では給電できない。
    // A zero duration at the target does not imply an available port.
    if (cs->capacity() <= 0 || !std::isfinite(cs->outPower()) || cs->outPower() <= 0)
    {
        return CSCost(MAX_COST);
    }

    // 待ち時間は評価する戦略だけが読み、重み付け前に利用可否を確認する。
    // Only the waiting strategy reads the wait. Check it before weighting.
    CSCost cost(routeCost);
    cost.chargeSeconds = cs->chargingTimeForRouting(this);
    if (strategy == CostStrategy::WAITING_SUM_COST)
    {
        cost.waiting = cs->estimatedWaitingTime();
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
    cost.yen = cs->priceForRouting() * _routingParams[toUnderlying(RoutingParamIndex::CS_YEN)];
    if (!std::isfinite(cost.chargeTime) || !std::isfinite(cost.waitCost)
        || !std::isfinite(cost.yen))
    {
        return CSCost(MAX_COST);
    }
    return cost;
}

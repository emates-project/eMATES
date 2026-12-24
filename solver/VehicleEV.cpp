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
        CSCost costs = (this->*callback)(router, rear, front, cs);
        // 充電時間・価格は重み付け済み。待ちを使う戦略では秒数を直接足す。
        // ChgTime and Yen are weighted. Strategies using Wait add unweighted seconds.
        constexpr double max_cost = MAX_COST; // リンカエラー発生防止 (g++ 13.3.0)
        double cost = std::min(max_cost,
                costs.route + costs.chargeTime + costs.yen + costs.waiting);
        cout << "search CS"
            << " veh " << id() << " CS " << cs->id()
            << " cost " << cost
            << " (Route " << costs.route
            << " ChgTime " << costs.chargeTime
            << " Yen " << costs.yen
            << " Wait " << costs.waiting
            << ")" << endl;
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
    return {randomNumberGenerator()->uniform(), 0, 0, 0};
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByEuclid(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    return {_location.position().distance(target->center()), 0, 0, 0};
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByCost(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    // 現在地〜CSのGV
    _prepareRouter(router);
    Route route = router->search(rear, front, {front, target});
    if (!route.isValid())
    {
        return {MAX_COST, 0, 0, 0};
    }

    return _costWithCharging(route.cost(), target);
}

//======================================================================
VehicleEV::CSCost VehicleEV::_costWithCharging(
        double routeCost, const Intersection* target)
{
    CSCost cost {routeCost, 0, 0, 0};
    auto cs = dynamic_cast<const CSNodeBase*>(target);
    if(cs)
    {
        // Reject unavailable charging before applying a possibly zero weight.
        const double seconds = cs->chargingTimeForRouting(this);
        if (!std::isfinite(seconds))
        {
            return {MAX_COST, 0, 0, 0};
        }
        cost.chargeTime = seconds * _routingParams[toUnderlying(RoutingParamIndex::CS_TIME)];
        // 価格に重みだけを掛ける。電力量 [kWh] や充電時間 [s] による換算はない。
        // Only the price weight applies here. No scaling by energy or duration.
        cost.yen = cs->priceForRouting()
            * _routingParams[toUnderlying(RoutingParamIndex::CS_YEN)];
    }
    else
    {
        // 非CSの目的地に直行する候補への固定加算 [cost]。
        // Fixed penalty [cost] for a direct trip to a non-CS destination.
        cost.route += CS_ENTRY_PENALTY;
    }

    return cost;
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalBySumCost(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    const Intersection* destination = _globalRoute.goal();
    if(destination == target)
    {
        // targetが目的地と同一なら、現在地〜CSのGVとする
        return evalByCost(router, rear, front, target);
    }

    // 現在地〜CS〜目的地のGV
    _prepareRouter(router);
    Route route = router->search(rear, front, {front, target, destination});
    if (!route.isValid())
    {
        return {MAX_COST, 0, 0, 0};
    }

    return _costWithCharging(route.cost(), target);
}

//======================================================================
VehicleEV::CSCost VehicleEV::evalByWaitingTimeSumCost(
        RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target)
{
    // 現在地〜CS〜目的地のGV
    CSCost cost = evalBySumCost(router, rear, front, target);
    if (cost.route >= MAX_COST)
    {
        return cost;
    }

    // 急速CSの待ち [s]。TIME と CS_TIME の重みは適用しない。
    // Fast-CS wait [s]. Neither TIME nor CS_TIME is applied.
    auto cs = dynamic_cast<const CSNodeBase*>(target);
    if(cs)
    {
        cost.waiting = cs->estimatedWaitingTime();
        if (!std::isfinite(cost.waiting))
        {
            return {MAX_COST, 0, 0, 0};
        }
    }

    return cost;
}

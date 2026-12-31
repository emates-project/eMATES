/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __VEHICLE_EV_ACTOR_HPP__
#define __VEHICLE_EV_ACTOR_HPP__

#include "VehicleEV.hpp"
#include "VehicleActor.hpp"
#include "EVLinkEnergy.hpp"

class VehicleEV;

// EV特有の挙動を表現するための拡張
// [EV]
class VehicleEVActor : public VehicleActor
{
public:
    VehicleEVActor();

    /**
     * @~japanese 行動する
     * @~english  Perform action
     */
    virtual void act() override;

    // 充電中の処理
    void charge();
    static void planDeparture(VehicleEV* ev, const Intersection* rear, const Intersection* front);

    // 起動時のみ設定し、走行中は読み取り専用とする。
    // Configure before the first step, then read only during simulation.
    static void configureStrategy(
        bool receiver, const std::string& value, const std::string& source);

    // Vehicleの処理を上書き（CS再探索処理を追加）
    // Vehicle版を呼び出すこともあるので注意
    void _runIntersection2Section() override;

    /// 単路からCSに移る
    void _runSection2CS(const Lane* arrivalLane);

    static void reportChargingFailure(
        const VehicleEV* ev, const char* reason, const Section* section, bool isolate);

private:
    bool _updateLane() override;
    bool _runSection2Intersection() override;
    const bool _recordsEnergy;
    EVLinkEnergy::Totals _leg;
    bool _hasLegSample = false;
    bool _plannedOnEntry = false;
    void _finishCSArrival(VehicleEV* ev);
    bool _checkDeparture(VehicleEV* ev);
    void _failChargingPlan(VehicleEV* ev, const Section* outgoing,
                           const VehicleEV::ChargingRouteTrial& trial);

    static VehicleEV::CSSearchStrategyFnPtr _ordinary, _receiver;
};

#endif // __VEHICLE_EV_ACTOR_HPP__

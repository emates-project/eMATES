/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleDeterminer.hpp
 */
#ifndef __VEHICLE_DETERMINER_HPP__
#define __VEHICLE_DETERMINER_HPP__

class Vehicle;

struct VehicleBodyProperty;
struct VehicleBehavior;
struct VehicleDecision;
struct VehicleLocation;
struct VehicleScene;

//######################################################################
/**
 * @~japanese 自動車エージェントの意思決定機能モジュール
 *
 * VehicleScene をもとに判断し， VehicleDecision を更新する．
 *
 * @~english  Decision-making module of car agent
 *
 * Make decision based on VehicleScene and update VehicleDecision.
 *
 * @~ @ingroup Vehicle
 */
class VehicleDeterminer
{
public:
    VehicleDeterminer()
    {
        _vehicle  = nullptr;
        _body     = nullptr;
        _behavior = nullptr;
        _decision = nullptr;
        _location = nullptr;
        _scene    = nullptr;
    };
    virtual ~VehicleDeterminer() {};

    /**
     * @~japanese 所有者とその部分クラスオブジェクトを登録する
     * @~english  Set owner and its part class objects
     */
    void setVehicle(
        Vehicle* vehicle, VehicleBodyProperty* body, VehicleBehavior* behavior,
        VehicleDecision* decision, VehicleLocation* location,
        VehicleScene* scene);

public:
    /**
     * @~japanese 意思決定する
     * @~english  Make decision
     */
    virtual void determine();

    // 実前車との非正車間の検出回数 / Real nonpositive gap observations.
    unsigned long nonpositiveGaps() const
    {
        return _nonpositiveGaps;
    }

protected:
    /**
     * @~japanese VirtualLeader をもとに加速度を決定する
     * @~english  Determine acceleration based on VirtualLeader
     */
    void _determineAcceleration();

public:
    /**
     * @~japanese 追従候補 [m/ms²]。速度と車間の制約の小さい方を使い、
     * 最大減速度で制限する。引数の単位は m, m/ms, ms。
     * @~english Following candidate [m/ms²]. Take the smaller speed or
     * spacing constraint and limit braking. Inputs are in m, m/ms and ms.
     */
    double calcAcceleration(
        double distance, double relVelocity, double desiredHeadway) const;

    /**
     * @~japanese 車線変更後に後車に要求する加速度 [m/ms²]。
     * 車間と希望車間 [m] から速度・車間の両方の負荷を見積もる。
     * @~english Acceleration demanded of the follower after a lane change
     * [m/ms²]. Include both penalties using the gap and desired gap [m].
     */
    double predictLaneChangeAcceleration(
        double distance, double safetyDistance) const;

    /// 車線変更予測の互換用入口 / Compatibility overload for gap prediction.
    double calcAcceleration(double distance, double safetyDistance) const;

    /**
     * @~japanese
     * Intelligent Driver Model+で用いられる安全距離を算出する
     *
     * @~english
     * Calculate safety distance used in Intelligent Driver Model+
     */
    double calcSafetyDistance(
        double velocity, double relVelocity, double desiredHeadway) const;

    //==================================================================
protected:
    /**
     * @~japanese 所有者
     * @~english  Owner
     */
    Vehicle* _vehicle;
    unsigned long _nonpositiveGaps = 0;

    //==================================================================
    /**
     * @~japanese
     * @name 所有者の部分クラスオブジェクトへのポインタ
     *
     * @~english
     * @name Pointers to part class objects of the owner
     */
    ///@{
protected:
    const VehicleBodyProperty* _body;
    VehicleBehavior*           _behavior;
    VehicleDecision*           _decision;
    const VehicleLocation*     _location;
    VehicleScene*              _scene;

    ///@}
};

#endif //__VEHICLE_DETERMINER_HPP__

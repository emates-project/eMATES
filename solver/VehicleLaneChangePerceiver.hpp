/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleLaneChangePerceiver.hpp
 */
#ifndef __VEHICLE_LANE_CHANGE_PERCEIVER_HPP__
#define __VEHICLE_LANE_CHANGE_PERCEIVER_HPP__

class Lane;
class LocalLaneRouter;
class Vehicle;

struct VehicleBehavior;
struct VehicleBodyProperty;
struct VehicleDecision;
struct VehicleLocalRoute;
struct VehicleLocation;
struct VehicleScene;

//######################################################################
/**
 * @~japanese 自動車エージェントの車線変更に関する認知機能モジュール
 *
 * VehicleScene を更新する．
 *
 * @~english  Recognition module for lane-change of car agent
 *
 * Update VehicleScene.
 *
 * @~ @ingroup Vehicle
 */
class VehicleLaneChangePerceiver
{
public:
    VehicleLaneChangePerceiver()
    {
        _vehicle     = nullptr;
        _behavior    = nullptr;
        _body        = nullptr;
        _decision    = nullptr;
        _localRoute  = nullptr;
        _location    = nullptr;
        _scene       = nullptr;
        _localRouter = nullptr;
    };
    ~VehicleLaneChangePerceiver() {};

    /**
     * @~japanese 所有者とその部分クラスオブジェクトを登録する
     * @~english  Set owner and its part class objects
     */
    void setVehicle(
        Vehicle* vehicle, VehicleBehavior* behavior, VehicleBodyProperty* body,
        VehicleDecision* decision, VehicleLocalRoute* localRoute,
        VehicleLocation* location, VehicleScene* scene,
        LocalLaneRouter* localRouter);

    //==================================================================
    /**
     * @~japanese @name 認知前処理
     * @~english  @name Pre-recognition processing
     */
    ///@{
public:
    /**
     * @~japanese 認知前の処理を行う
     * @~english  Perform pre-recognition processing
     */
    void preperceive();

    ///@}

    //==================================================================
    /**
     * @~japanese @name 認知
     * @~english  @name Recognition
     */
    ///@{
public:
    /**
     * @~japanese 車線変更のために周囲の状況を認識する
     * @~english  Recognize surroundings for lane-change
     */
    virtual void perceive();

protected:
    /**
     * @~japanese
     * 車線変更先の車線の先行車と後続車を探索する
     *
     * @~english
     * Search for preceding and following cars on the lane to change to
     */
    void _searchAdjLeaderAndFollower();

    /**
     * @~japanese
     * 自分の前方に割り込もうとする車両を探索する
     *
     * @attention
     * すべての車両の preperceive() が終わってから呼び出される必要がある
     *
     * @~english
     * Search for the car trying to cut interrupting into the front of
     * the subject car
     *
     * @attention
     * Must be called after preperceive() on all cars
     */
    void _searchInterruptingLeader();

    /**
     * @~japanese 車線変更用希望ヘッドウェイを更新する
     * @~english  Update desired headway for lane-change
     */
    void _renewDesiredHeadwayForLaneChange();

    /**
     * @~japanese 仮想先行車をセットする
     * @~english  Set virtual leader for lane-change
     */
    void _setVirtualLeadersForLaneChange();

    ///@}

    //==================================================================
protected:
    /**
     * @~japanese 所有者
     * @~english  Owner
     */
    Vehicle* _vehicle;

    //==================================================================
    /**
     * @~japanese
     * @name 所有者の部分クラスオブジェクトへのポインタ
     *
     * @~english
     * @name Pointers to the part class objects of the owner
     */
    ///@{
protected:
    VehicleBehavior*           _behavior;
    const VehicleBodyProperty* _body;
    VehicleDecision*           _decision;
    const VehicleLocalRoute*   _localRoute;
    const VehicleLocation*     _location;
    VehicleScene*              _scene;
    LocalLaneRouter*           _localRouter;

    ///@}
};

// 速度効用の正規化係数 / Normalization for speed incentive [m/s]
constexpr double VELOCITY_GAIN = 19.444444;

#endif //__VEHICLE_LANE_CHANGE_PERCEIVER_HPP__

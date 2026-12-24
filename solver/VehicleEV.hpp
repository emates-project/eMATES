/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __VEHICLE_EV_HPP__
#define __VEHICLE_EV_HPP__

#include "Vehicle.hpp"
#include "VehicleEV.hpp"

// [EV]
class RouterBase;
class VehicleEV : public Vehicle {

public:
  VehicleEV();
  virtual ~VehicleEV() = default;

protected:

  // CS候補の評価値の上限。到達不能・給電不能にも使用する。
  // Score ceiling and sentinel for unavailable candidates.
  constexpr static double MAX_COST = 1e10;

  //--------------------------------------------------
  // 状態関連

  /// 目的CS
  /// 目的地直行の場合もあるため、Intersection* とした
  Intersection* _targetCS {nullptr};
  // 最後に到達したCS（旧 _stopCSTemp）
  const Intersection* _visitedCS {nullptr};

  // 充電走行フラグ
  bool _isRunningToCharge {false};

  // CS充電中フラグ
  bool _isChargingInCS {false};

  // EVの充電待ち用フラグ
  bool _waiting {false};

  /// 充電残量[Wsec]
  double _batteryRemain {0};

  /// 初期充電率
  double _initialSOC {0};

  /// 充電電力量[Wsec]
  double _chargingValue {0};

  /// 電装品＋空調等の消費電力[Wsec]
  double _accessory {200.0};

  /// 充電走行開始時の閾値の設定
  double _threshold {0.2};

  /// CSの待ち時間を受け取れるか
  bool _canReceiveWaitingInfo {false};

  double _swapTime {0};

  //--------------------------------------------------
  // 挙動・行動関連

  //--------------------------------------------------
  // CS関連ログ

  ulint _startChargingTime {0};

  ulint _restartTime {0};

  ulint _waitingLineEntryTime {0};

public:
  //--------------------------------------------------
  // 状態関連

  double chargingValue() const
  {
    return _chargingValue;
  }
  void setChargingValue(double value)
  {
    _chargingValue = value;
  }
  void addBatteryRemain(double value)
  {
    _batteryRemain += value;
  }
  double batteryRemain() const
  {
    return _batteryRemain;
  }

  // 目的CSを返す
  Intersection* targetCS()
  {
    return _targetCS;
  }
  void setTargetCS(Intersection* cs)
  {
    _targetCS = cs;
  }

  // 到達済みCS
  const Intersection* visitedCS()
  {
      return _visitedCS;
  }
  void setVisitedCS(const Intersection* cs)
  {
    _visitedCS = cs;
  }

  void setRunningToCharge(bool state)
  {
    _isRunningToCharge = state;
  }

  /// 充電フラグが立っているか返す
  bool isRunningToCharge() const
  {
    return _isRunningToCharge;
  }

  // _onChargingを設定する
  void setChargingInCS(bool state);

  bool isChargingInCS() const
  {
    return _isChargingInCS;
  }

  // _waitingを設定する
  void setWaiting(bool state)
  {
    _waiting = state;
  }

  bool isWaiting()
  {
    return _waiting;
  }

  /// 充電率を返す
  double SOC();

  /// 初期充電率を返す
  double initialSOC() const
  {
    return _initialSOC;
  }

  // 初期SOCを設定する
  // 注意：EVの車両属性（充電容量）設定後に実行すること
  void setInitialSOC();

  bool threshold()
  {
    return SOC() < _threshold;
  }

  /// 電池特性を返す
  // Battery Characteristics
  double BC();

  /// 回生率を返す
  double regenerativeRate() const;

  void setSwapTime(int time)
  {
    _swapTime = time;
  }

  int swapTime() const
  {
    return _swapTime;
  }

  double accessory() const
  {
    return _accessory;
  }

  //--------------------------------------------------
  // 挙動・行動関連

public:
  // search CS ログの各項。[cost] は RoutingParamIndex の重みで決まる一般化費用。
  // Logged search CS terms. The routing weights define the unit [cost].
  struct CSCost{
    double route;      // 経路 / Route [cost], EUCLID [m], RANDOM [無次元 / dimensionless]
    double chargeTime; // 自車の充電 / ChgTime [cost] = [s] × CS_TIME [cost/s]
    double yen;        // 価格項 / Yen [cost] = priceForRouting() × CS_YEN
    double waiting;    // 未換算の待ち / Wait [simulation steps]
    CSCost(double route_, double chargeTime_, double yen_, double waiting_) :
        route(route_), chargeTime(chargeTime_), yen(yen_), waiting(waiting_){}
  };
  // CS探索の戦略メソッドのポインタ型
  using CSSearchStrategyFnPtr =
      CSCost (VehicleEV::*)(RouterBase*, const Intersection*, const Intersection*, const Intersection*);

  // CS探索：callbackを切り替えて使う
  // NOTE 目的地直行の可能性があるため、CSでないIntersectionも返しうる。
  Intersection* searchCS(CSSearchStrategyFnPtr callback);

  /// CS探索 ランダム
  CSCost evalByRandom(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

  /// CS探索 ユークリッド距離
  CSCost evalByEuclid(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

  /// CS探索 経路探索あり
  CSCost evalByCost(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

  /// CS探索 経由ありの経路探索
  CSCost evalBySumCost(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

  // CS探索 経由ありの経路探索 推定待ち時間考慮
  CSCost evalByWaitingTimeSumCost(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

  // CS探索 経由ありの経路探索 未来の推定待ち時間考慮
  CSCost evalByFutureWaitingTimeSumCost(
          RouterBase* router, const Intersection* rear, const Intersection* front, const Intersection* target);

protected:

  /// CS探索時の経路探索機準備
  void _prepareRouter(RouterBase* router);

  // 直行・経由で共通の充電時間と料金を経路費用に加える
  CSCost _costWithCharging(double routeCost, const Intersection* target);

public:
  //--------------------------------------------------
  // CS関連ログ

  /// CSの入庫時刻を指定する
  void setStartChargingTime(ulint startChargingTime)
  {
    _startChargingTime = startChargingTime;
  }

  /// CSの入庫時刻を取得する
  ulint startChargingTime() const
  {
    return _startChargingTime;
  }

  /// CSからの再出発時刻を指定する
  void setRestartTime(ulint restartTime)
  {
    _restartTime = restartTime;
  }

  /// CSからの再出発時刻を取得する
  ulint restartTime() const
  {
    return _restartTime;
  }

  // CSのwaitingLineに入庫した時刻を登録する
  void setWaitingLineEntryTime(ulint waitingLineEntryTime)
  {
    _waitingLineEntryTime = waitingLineEntryTime;
  }

  // CSのwaitingLineに入庫した時刻を取得する
  ulint waitingLineEntryTime() const
  {
    return _waitingLineEntryTime;
  }

  bool canReceiveWaitingInfo() const
  {
      return _canReceiveWaitingInfo;
  }

};

#endif // __VEHICLE_EV_HPP__

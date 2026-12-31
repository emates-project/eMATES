/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __VEHICLE_EV_HPP__
#define __VEHICLE_EV_HPP__

#include "Vehicle.hpp"
#include "ChargingVisit.hpp"
#include "ChargingDecisionSchedule.hpp"
#include "ChargingChoices.hpp"
#include "EVChargingAction.hpp"
#include <memory>
#include <random>
#include "CSWaitInformation.hpp"
#include "EVDrivetrain.hpp"
#include "EVExternalCS.hpp"
#include "VehicleEVAuxiliary.hpp"
#include <vector>

// [EV]
class RouterBase;
class TrialArrivalBatch;
class VehicleEV : public Vehicle {

public:
  VehicleEV();
  virtual ~VehicleEV() = default;

  // 1回の更新結果 [J]。実増減は符号付き。超過と不足は非負。
  // One update [J]. The actual change is signed, overflow and deficit are not.
  struct BatteryChange
  {
    double deltaJ;
    double rejectedJ;
    double unmetJ;
  };

  // 直近の充電1刻みの実績 [J]。Whへの換算は集計・表示用。
  // Actual energy for the last charging step [J], with Wh for reporting.
  struct ChargingEnergy
  {
    double inputJ;
    double batteryJ;
    double lossJ;

    double inputWh() const { return inputJ / 3600.0; }
    double batteryWh() const { return batteryJ / 3600.0; }
    double lossWh() const { return lossJ / 3600.0; }
  };

  // 走行・充電・未更新を区別する当該ステップの電池収支 [J]。
  // Current battery balance [J]. A stopped road EV still supplies a road sample.
  struct StepEnergy
  {
    enum class Kind { None, Road, Station };
    Kind kind = Kind::None;
    BatteryChange change {};
    ev_energy::DrivingEnergy drive;
    ChargingEnergy station {};

    bool hasRoadSample() const { return kind == Kind::Road; }
    // 回生超過なら負値。 / Net road use is negative when the battery gains energy.
    double netRoadJ() const { return hasRoadSample() ? -change.deltaJ : 0; }
    double batteryRegenJ() const { return hasRoadSample() ? std::max(0.0, change.deltaJ) : 0; }
    // 受入回生には電池に入らず同時に補機へ供給した分も含む。
    // Accepted recovery includes the portion used directly by auxiliaries.
    double acceptedRegenJ() const { return drive.auxiliaryFromRegenJ() + batteryRegenJ(); }
  };

protected:

  // CS候補の評価値の上限。到達不能・給電不能にも使用する。
  // Score ceiling and sentinel for unavailable candidates.
  constexpr static double MAX_COST = charging_choice::maxCost;

  //--------------------------------------------------
  // 状態関連

  /// 目的CS
  /// 目的地直行の場合もあるため、Intersection* とした
  Intersection* _targetCS {nullptr};
  ChargingDecisionSchedule _chargingSchedule;
  // 最後に新しい目標を経路へ確定した時刻 [ms]。再評価では更新しない。
  // Last commitment to a different target [ms]. Re-evaluation leaves this unchanged.
  ulint _targetSinceMs {0};
  charging_action::Plan _committedAction;
  charging_quantity::Plan _quantity;

  // 充電走行フラグ
  bool _isRunningToCharge {false};

  // CS充電中フラグ
  bool _isChargingInCS {false};

  // EVの充電待ち用フラグ
  bool _waiting {false};

  /// 充電残量[Wsec]
  double _batteryRemain {0};
  BatteryChange _lastBatteryChange {};
  StepEnergy::Kind _energyKind {StepEnergy::Kind::None};
  ev_energy::DrivingEnergy _lastDrivingEnergy;

  /// 初期充電率
  double _initialSOC {0};
  const double _chargingTriggerSOC;

  ChargingEnergy _lastChargingEnergy {};

  ev_energy::AuxiliaryPower _auxiliaryPower;
  ev_energy::AuxiliaryEnergy _auxiliaryEnergy;

  /// CSの待ち時間を受け取れるか
  bool _canReceiveWaitingInfo {false};

  double _swapTime {0};

  //--------------------------------------------------
  // 挙動・行動関連

  //--------------------------------------------------
  // CS関連ログ

  std::vector<ChargingVisit> _visits;

public:
  //--------------------------------------------------
  // 状態関連

  double chargingValue() const
  {
    return _lastChargingEnergy.batteryJ;
  }
  void setChargingValue(double value)
  {
    setChargingEnergy(value, value);
  }
  void setChargingEnergy(double inputJ, double batteryJ)
  {
    _lastChargingEnergy = {inputJ, batteryJ, inputJ - batteryJ};
  }
  ChargingEnergy lastChargingEnergy() const
  {
    return _lastChargingEnergy;
  }
  BatteryChange addBatteryRemain(double requestedJ);
  // CS の設定済み変換効率を使い、受入量を返す [J]。
  // Apply a station's configured efficiency and return accepted battery joules.
  double applyStationEnergy(double requestedJ, double efficiency);
  void beginEnergyStep() { _energyKind = StepEnergy::Kind::None; }
  StepEnergy stepEnergy() const;
  BatteryChange lastBatteryChange() const
  {
    return _lastBatteryChange;
  }
  double batteryRemain() const
  {
    return _batteryRemain;
  }

  // 目的CSを返す
  Intersection* targetCS() const
  {
    return _targetCS;
  }
  bool skipsChargingAdmission() const { return _committedAction.skipsAdmission(); }
  const std::string* departureContinuation() const;
  void setTargetCS(Intersection* cs)
  {
    if (!cs)
    {
        _chargingSchedule = {};
        _deferred.reset();
    }
    if (cs != _targetCS) _quantity = charging_quantity::Plan();
    _targetCS = cs;
  }

  const charging_quantity::Plan& chargingQuantity() const { return _quantity; }

  charging_quantity::Session* quantitySession(const Intersection* cs)
  {
      if (_visits.empty() || _visits.back().station != cs || !_waiting
          || !_visits.back().quantity.plan.enabled) return nullptr;
      return &_visits.back().quantity;
  }

  // 到達済みCS
  const Intersection* visitedCS() const
  {
      return _visits.empty() ? nullptr : _visits.back().station;
  }
  // 通過と入庫の両方を記録する。充電訪問の実績には加えない。
  // Track physical arrivals, including pass-throughs, separately from charging visits.
  void recordFastStationArrival(const Intersection* station);

  void setRunningToCharge(bool state)
  {
    if (!state)
    {
        _chargingSchedule = {};
        _deferred.reset();
    }
    _isRunningToCharge = state;
  }

  // 要求を登録するだけで、交差点流出までは経路を変えない。
  // Register requests without changing the route until an intersection exit.
  void requestChargingDecision(ChargingDecisionSchedule::Reason reason);
  bool chargingDecisionDue(const Intersection* rear, const Intersection* front);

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

  bool isWaiting() const
  {
    return _waiting;
  }

  /// 充電率を返す
  double SOC() const;

  /// 初期充電率を返す
  double initialSOC() const
  {
    return _initialSOC;
  }

  // 初期SOCを設定する
  // 注意：EVの車両属性（充電容量）設定後に実行すること
  void setInitialSOC();

  // 走行中の要求と起動時の予備量検査で同じ設定値を使う。
  // Share the configured trigger between on-road requests and startup validation.
  static double chargingTriggerSOC();
  double routingReserveJ() const;

  bool threshold() const
  {
    return SOC() < _chargingTriggerSOC;
  }

  /// 電池特性を返す
  // Battery Characteristics
  double BC();

  // 互換式の回生率。特性表を使った収支は lastDrivingEnergy() で取得する。
  // Legacy acceleration factor. See lastDrivingEnergy() for mapped results.
  double regenerativeRate() const;

  void setSwapTime(int time)
  {
    _swapTime = time;
  }

  int swapTime() const
  {
    return _swapTime;
  }

  // 走行と単路・交差点の予測で同じ負荷を使う。
  // Shared by driving and section/junction forecasts [W].
  void setAccessoryPowerW(double watts)
  {
      _auxiliaryPower = ev_energy::AuxiliaryPower();
      _auxiliaryPower.baseW = watts;
  }
  void setAuxiliaryPower(const ev_energy::AuxiliaryPower& power) { _auxiliaryPower = power; }
  double accessoryPowerW() const { return _auxiliaryPower.totalW(); }
  bool hasSplitAuxiliary() const { return _auxiliaryPower.split; }

  // 道路上の補機需要の累計 [J]。停止中の値は内数。
  // Cumulative on-road demand [J], including the stopped subset.
  const ev_energy::AuxiliaryEnergy& auxiliaryEnergy() const { return _auxiliaryEnergy; }

  // 走行時の補機消費 [J/step] / Accessory energy per driving step [J].
  double accessory() const;

  // 車輪仕事から電池の実増減を求める / Update the battery from wheel work [J].
  BatteryChange applyDrivingEnergy(double workJ);
  const ev_energy::DrivingEnergy& lastDrivingEnergy() const { return _lastDrivingEnergy; }

  //--------------------------------------------------
  // 挙動・行動関連

public:
  // search CS ログの各項。[cost] は RoutingParamIndex の重みで決まる一般化費用。
  // Logged search CS terms. The routing weights define the unit [cost].
  struct CSCost
  {
    explicit CSCost(double routeCost) : route(routeCost) {}

    // 旧形式は待ちの重み1を前提とし、給電の生秒数を持たない。
    // Legacy callbacks pass a unit-weight wait and no raw service time.
    CSCost(double routeCost, double serviceCost, double priceCost, double waitSeconds)
        : route(routeCost), chargeTime(serviceCost), yen(priceCost),
          waitCost(waitSeconds), waiting(waitSeconds) {}

    double route;             // 経路・通過費用 / Route [cost], EUCLID [m], RANDOM [0,1]
    double chargeTime {0};    // 給電費用 / ChgTime [cost] = chargeSeconds × CS_TIME
    double yen {0};           // 価格項 / Yen [cost] = priceForRouting() × CS_YEN
    double tariff {0};        // 料金の原値 / Unweighted price input
    double waitCost {0};      // 待ち費用 / WaitCost [cost] = waiting × CS_WAIT_TIME
    double chargeSeconds {0}; // 自車の給電 / Own service [s]
    double waiting {0};       // 評価対象の待ち / Wait considered by the strategy [s]
    unsigned int passCount {0}; // 非充電通過 / Fast-station passes without service

    double passage {0}; // 通過施設ごとの重み付き費用の合計 / Sum over unserved stations [cost]
    double passCost() const { return passage; }
    double roadCost() const { return route - passCost(); }

    // 比較時点での残り全区間を使う。COST の順位には加算しない。
    // Full remaining trip at this decision. Never add this to the COST score.
    enum class Delta { NotTried, NoDirect, InvalidPlan, Available };
    Delta delta {Delta::NotTried};
    double deltaRoad {0};
    const char* deltaReason() const;

    double total() const;
  };
  // CS探索の戦略メソッドのポインタ型
  using CSSearchStrategyFnPtr =
      CSCost (VehicleEV::*)(RouterBase*, const Intersection*, const Intersection*, const Intersection*);

  // CS探索：callbackを切り替えて使う
  // NOTE 目的地直行の可能性があるため、CSでないIntersectionも返しうる。
  Intersection* searchCS(CSSearchStrategyFnPtr callback);

  // 候補の試算結果。走行中の経路・目標は確定まで変えない。
  // A proposal is separate from both the active route and the selected target.
  struct ChargingRouteTrial
  {
    charging_action::Plan action;
    // 指定した訪問の到着・出発予測。進入元なしは予測未取得。
    // Predicted arrival and departure for the designated visit. Null means unobserved.
    struct Visit
    {
        const Intersection* approach {nullptr};
        double arrivalMs {0}, arrivalJ {0};
        double departureMs {0}, departureJ {0};
        double serviceSeconds {0};
        charging_quantity::Plan quantity;
        CSWaitInformation wait {CSWaitInformation::Status::NoObservation, 0, 0, 0};
    };
    Visit visit;
    bool roadFound {false};
    bool energyChecked {false};
    // 電池制約は別途判定する。経路探索失敗から電欠を推定しない。
    // Reserve battery infeasibility for an explicit energy check.
    enum class Status { Valid, NoRoute, InvalidInput, BatteryInfeasible, Unavailable,
                        MissingForecast, ContinuationUnavailable };
    Status status {Status::InvalidInput};
    const Section* failedSection {nullptr};
    const char* reason() const;
    bool canKeepCurrent {false};
    // 実際の流出先で選択可能な全案が予測電力量不足の場合に限る。
    // Only a proven energy shortfall on all remaining usable plans.
    bool energyOnlyFailure {false};
    // 当初経路の判定と、候補全体の探索状況を分ける。
    // A rejected path is not proof that its destination is unreachable.
    enum class Alternatives { NotTried, Found, Exhausted, Incomplete };
    Alternatives alternatives {Alternatives::NotTried};
    const char* alternativeResult() const;
    const Intersection* target {nullptr};
    std::vector<const Intersection*> gates;
    Route route;
    double costToTarget {0}; // 候補までの累積経路費用 / Prefix [cost]
    double decisionCost {0}; // 選択時点の比較費用 / Score at the time of choice
    unsigned int passesToTarget {0};
    unsigned int passesToGoal {0};
    double passCostToTarget {0};
    double passCostToGoal {0};
    // 最終単路の直後。域外案を試算しても域内の行程は変えない。
    // Immediately after the last internal section, before any external leg.
    double terminalTimeMs {0};
    double terminalEnergyJ {0};
    ev_external::Options external;

    ChargingRouteTrial() { route.setIsValid(false); }
    bool valid() const { return status == Status::Valid; }
  };
  // 診断や確率選択が必要なときだけ全経路を保持する。
  // Keep every trial only for diagnostics or an explicit alternative selection rule.
  struct ChargingCandidates
  {
      charging_choice::Options options; // 実行可能な案のみ / Eligible plans only
      std::vector<ChargingRouteTrial> plans;
      std::vector<CSCost> costs;
      void add(const Intersection* candidate, const Intersection* goal,
               ChargingRouteTrial&& trial, const CSCost& cost);
      void compareRoadCosts(const Intersection* goal);
  };
  void priceChargingActions(ChargingCandidates& candidates) const;
  ChargingRouteTrial trialChargingRoute(
      const Intersection* rear, const Intersection* front, const Intersection* target);
  ChargingRouteTrial selectChargingRoute(
      CSSearchStrategyFnPtr callback, const Intersection* rear, const Intersection* front,
      ChargingCandidates* evaluated = nullptr);
  // 拒否時は実際の出口で一度だけ再選択。代替不能なら未完了として記録する。
  // Replan once for the physical exit. Account for trips without an alternative.
  void recoverAdmission(const Intersection* station, CSSearchStrategyFnPtr strategy);
  // 現在の進行方向と必須ゲートに一致する試算だけを確定する。
  // Commit only a proposal matching the current exit and mandatory gates.
  bool commitChargingRoute(const ChargingRouteTrial& trial);
  // 先送りは候補を予約せず、現経路と必須の経由地を変更しない。
  // Deferral reserves no charger and changes neither the route nor its required stops.
  bool acceptChargingDecision(const ChargingRouteTrial& trial);
  bool hasDeferredCharging() const { return bool(_deferred); }
  void retireInfeasibleTrip(
      const Intersection* rear, const Intersection* front, const ChargingRouteTrial& trial);
  // 採用済みの経路でも、現在位置・残量から再確認する。
  // Recheck a retained plan from the current position and state of charge.
  bool canKeepChargingRoute(const Intersection* rear, const Intersection* front,
                            ChargingRouteTrial* failure = nullptr) const;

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

  // 経路の通行可否と別の系列 / Independent of road availability draws.
  std::minstd_rand _choiceEngine;

  ChargingRouteTrial::Status _checkRouteEnergy(
      const Route& route, std::size_t first, const Intersection* target,
      const std::vector<const Intersection*>& gates, const Section*& failedSection,
      ChargingRouteTrial* trial = nullptr, double fixedTargetJ = -1) const;
  ChargingRouteTrial _trialChargingRoute(
      RouterBase* router, RandomNumberGenerator& samples, const Intersection* rear,
      const Intersection* front, const Intersection* target,
      TrialArrivalBatch* arrivals = nullptr);

  struct Deferred
  {
      ChargingRouteTrial plan;
      const Intersection* point;
      std::uint64_t deadlineMs;
      int initialPosition;
  };
  std::unique_ptr<Deferred> _deferred;
  using StationHistory = std::vector<const Intersection*>;
  std::unique_ptr<StationHistory> _reachedFastStations;
  std::unique_ptr<StationHistory> _refusedStations;
  bool _recoveringAdmission = false;
  bool _onFinalCorridor() const;
  bool _missedChargingTurn(const Intersection* rear, const Intersection* front) const;
  bool _canKeepPlan(const Route& active, int pos, const Intersection* target,
                    const Intersection* rear, const Intersection* front,
                    ChargingRouteTrial* failure, double fixedTargetJ = -1) const;

  enum class CostStrategy { COST, SUM_COST, WAITING_SUM_COST };

  // 経路の範囲と待ち時間の採否を戦略ごとに決める。
  // Choose the route extent and whether to include waiting by strategy.
  CSCost _routeCost(RouterBase* router, const Intersection* rear,
                    const Intersection* front, const Intersection* target,
                    CostStrategy strategy);
  CSCost _scoreTrial(const ChargingRouteTrial& trial, CostStrategy strategy);
  CSCost _costWithCharging(double routeCost, const Intersection* target,
                           CostStrategy strategy = CostStrategy::COST,
                           const ChargingRouteTrial::Visit* visit = nullptr);

public:
  //--------------------------------------------------
  // CS関連ログ

  void enterCS(const Intersection* station, ulint now)
  {
      _chargingSchedule = {};
      _deferred.reset();
      _visits.emplace_back(station, now, SOC());
      if (_quantity.enabled && _targetCS == station)
      {
          auto& session = _visits.back().quantity;
          session.plan = _quantity;
          session.confirmedJ = std::max(0.0, _quantity.targetJ - batteryRemain());
      }
  }

  void finishCharging(ulint now)
  {
      if (_visits.empty() || _visits.back().stage != ChargingVisit::Stage::Charging) return;
      auto& visit = _visits.back();
      visit.finish = now;
      visit.finishSOC = SOC();
      visit.stage = ChargingVisit::Stage::Charged;
  }

  void setRestartTime(ulint now)
  {
      if (_visits.empty() || _visits.back().stage != ChargingVisit::Stage::Charged) return;
      auto& visit = _visits.back();
      visit.restart = now;
      visit.stage = ChargingVisit::Stage::Restarted;
  }

  const std::vector<ChargingVisit>& chargingVisits() const
  {
      return _visits;
  }

  ulint startChargingTime() const
  {
      return _visits.empty() ? 0 : _visits.back().start;
  }

  ulint restartTime() const
  {
      return _visits.empty() ? 0 : _visits.back().restart;
  }

  // CSのwaitingLineに入庫した時刻を取得する
  ulint waitingLineEntryTime() const
  {
      return _visits.empty() ? 0 : _visits.back().entry;
  }

  bool canReceiveWaitingInfo() const
  {
      return _canReceiveWaitingInfo;
  }

};

#endif // __VEHICLE_EV_HPP__

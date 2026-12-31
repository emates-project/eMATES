/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __CS_NODE_BASE_HPP__
#define __CS_NODE_BASE_HPP__

#include "Charger.hpp"
#include "CSWaitInformation.hpp"
#include "EVChargingCurve.hpp"
#include "ODNode.hpp"
#include <cstddef>
#include <limits>
#include <mutex>
#include <string>
#include <vector>

class RoadMap;
class VehicleEV;
class VehicleEVBodyProperty;
namespace site_power { struct Load; }

/// CSノードの基底クラス [EV]
/*
 * Intersectionの派生クラスのODNodeの派生クラス
 *
 */
class CSNodeBase : public ODNode{
public:
    CSNodeBase(const std::string& id, const std::string& type, RoadMap* parent);
    virtual ~CSNodeBase(){}

    // 行き止まりかどうかを設定する
    void setDeadend(bool deadend)
    {
        _deadend = deadend;
    }
    // 行き止まりかどうかを返す
    bool deadend() const
    {
        return _deadend;
    }

    // 通過規則は充電利用時の折り返しを決める道路形状とは独立。
    // Passage rules do not change the turnaround used by a charging vehicle.
    enum class PassagePolicy { Auto, Allow, Forbid };

    void setPassagePolicy(PassagePolicy policy, double metres, double seconds,
                          std::size_t sourceLine = 0)
    {
        _passagePolicy = policy;
        _passageMetres = metres;
        _passageSeconds = seconds;
        _csListLine = sourceLine;
    }

    PassagePolicy passagePolicy() const { return _passagePolicy; }
    std::size_t csListLine() const { return _csListLine; }

    bool allowsPassage() const
    {
        return _passagePolicy == PassagePolicy::Allow
            || (_passagePolicy == PassagePolicy::Auto && !deadend());
    }

    // 充電しない通過1回の追加距離 [m] と追加時間 [s]。重み付け前の値。
    // Unweighted extra metres and seconds per non-charging traversal.
    double passageMetres() const { return _passageMetres; }
    double passageSeconds() const { return _passageSeconds; }

    // 占有時間を加算する
    void sumOccupancy();
    // 占有時間を返す
    long long occupancy() const;

    // 電池側の受入量 [J] をステップ値に加える。 / Add battery gain [J] to this step.
    void sumCharge(double chargingValue);

    // ステップ値を初期化する。 / Reset this step's battery gain.
    void initCharge();

    // 当該ステップの電池側受入量 [J] / Battery gain in this step [J].
    double instantaneousCharge() const;

    // 受入量 [J] を累計に加える。 / Add accepted energy [J] to the total.
    void integrated(double instantaneousCharge);

    // 電池側の累計受入量 [J] / Cumulative battery gain [J].
    double integratedCharge() const;

    // 累計受入量を初期化する。 / Reset cumulative battery gain.
    void initIntegrated();

    // 構内枠の確認と訪問・待機列の確定を施設ごとに同期する。
    // Check and commit membership and the visit under one station lock.
    enum class Admission { Accepted, Full, Skipped, Invalid };
    Admission addEV(VehicleEV* vehicle);

    // 再探索用の参考値。空き枠は予約しない。 / Advisory only, never a reservation.
    bool hasAdmissionSpace() const;

    // 待機列から削除する
    virtual void removeEV(VehicleEV* vehicle);

    // 充電中を含む待機列のコピー。車両の生存期間を延長しない。
    // Copy membership including charging vehicles, without extending their lifetime.
    std::vector<VehicleEV*> waitingVehicles() const;

    // 接続車と構内待機車の合計 / All EVs on site, including those on ports.
    std::size_t onSiteCount() const;

    // 1刻み分を電池とCSの両方に反映し、目標に達したかを返す。
    // Apply a charging step to both the battery and station, returning target status.
    bool applyChargingStep(VehicleEV* vehicle);

    // 定格と制御上限の共通基準。設定は初期化時のみ。
    // The rating and command share one power basis, fixed at initialization.
    enum class PowerBasis { Battery, AC };
    static bool validEfficiency(double value) { return value > 0 && value <= 1; }
    bool setChargingConversion(PowerBasis basis, double efficiency);
    double chargingEfficiency() const { return _chargingEfficiency; }
    double batteryPowerKW() const;

    // 定格と同じ基準点の施設合計 [kW]。刻み間に設定する。0 は休止。
    // Total kW on the same basis as the rating. Configure between steps.
    bool setSitePowerKW(double value);
    double sitePowerKW() const { return _sitePowerKW; }
    // 新規の給電先として利用可能か。既に接続中の車両や道路通過には適用しない。
    // Availability for new charging visits, not existing connections or road access.
    bool availableForCharging() const { return capacity() > 0 && batteryPowerKW() > 0; }
    static constexpr double chargingTargetSOC() { return 0.8; }

    // 同時充電口数を設定する / Configure simultaneous charging ports.
    virtual void setCapacity(int capacity) = 0;
    // kW性能（定格）を設定する
    virtual void setRatingPower(double ratingPower) = 0;
    // kW性能（制御値）を設定する
    virtual void setOutPower(double outPower) = 0;

    // 同時充電口数。待機枠は充電口にならない。
    // Number of ports. Waiting spaces never provide charging service.
    int capacity() const;

    // 設定は初期化時のみ。未指定時は既存の無制限待ちを維持する。
    // Set once at startup. Omission preserves the unlimited waiting queue.
    bool setWaitingSpaces(int spaces)
    {
        if (spaces < 0) return false;
        _waitingSpaces = spaces;
        return true;
    }
    bool hasAdmissionLimit() const { return _waitingSpaces >= 0; }
    std::size_t admissionLimit() const
    {
        return hasAdmissionLimit()
            ? static_cast<std::size_t>(_capacity) + _waitingSpaces
            : std::numeric_limits<std::size_t>::max();
    }

    // 設定した基準点での制御値 [kW]。既定は電池側。
    // Effective limit [kW] on the configured side, battery by default.
    double outPower() const;

    // 自車の充電時間 [s]。待ち時間は含めない。
    virtual double chargingTimeForRouting(VehicleEV* ev) const;

    // 到着時残量を仮定した候補の受入量と給電時間。待ちは制限時間に含めない。
    // Battery gain and service time for a trial arrival. Waiting does not spend the limit.
    ev_energy::Charge arrivalCharge(
        const VehicleEVBodyProperty& body, double startJ, double targetJ,
        double seconds = std::numeric_limits<double>::infinity()) const;

    // 定出力で指定した目標まで充電する秒数。達成済みは0、給電不能は正の無限大。
    // Single port, powerKW measured at the battery, including alternative targets.
    static double chargingDurationSeconds(
        double capacityJ, double startJ, double targetJ, double powerKW);

    // 現在枠の価格。単位は設定元に依存する。
    // Current-slot price in the units supplied to ChargerBase::prices().
    virtual double priceForRouting() const = 0;

    // 捌け台数を返す
    int servedEV() const;

    // 充電器を返す
    // 並列行動中は充電器の割当を直接参照・変更しない。
    // Inspect or change raw charger assignments only outside parallel actions.
    virtual ChargerBase* charger(int cgrId) const = 0;

    // 推定待ち時間 [s]。普通CSでは0。
    // Estimated wait [s], zero at a normal station.
    virtual double estimatedWaitingTime() const
    {
        return 0;
    }

    // 施設の実際の状態とは独立した、経路選択向けの情報。
    // Information for routing, independent of physical admission and service.
    virtual CSWaitInformation waitingInformation(bool, ulint) const
    {
        return {CSWaitInformation::Status::Live, estimatedWaitingTime(), 0, 0};
    }

    // 推定待ち時間の更新
    virtual void renewEstimatedWaitingTime() { }

    // kW性能（定格）を返す -- Fastのみ
    // 充電器（リスト）を返す -- Fastのみ
protected:
    // 入退庫・割当・給電実績に共通のCS単位のロック。車線のロックとは独立。
    // Serialize membership, assignment and delivery per station, independently of lane locks.
    mutable std::mutex _stationMutex;

    // 道路形状が行き止まり型なら true
    // CSNodeNormal はすべてfalse
    // CSNodeFast のうち、2方向の道路に流入出できるものはfalse
    bool _deadend {false};
    PassagePolicy _passagePolicy {PassagePolicy::Auto};
    std::size_t _csListLine {0};
    double _passageMetres {0};
    double _passageSeconds {0};

    int _capacity {0};      // 充電口数 / ports
    int _waitingSpaces {-1}; // 追加待機枠 / extra spaces, -1 when unspecified

    // 捌け台数
    int _servedEV;

    // 占有時間
    long long _occupancy;

    // 電池側の充電電力量（瞬時）[J] / Actual battery gain, excluding losses.
    double _instantaneousCharge {0.0};

    // 電池側の累計受入量 [J] / Cumulative battery gain [J].
    double _integratedCharge;

    // 個別制御の有効期間は接続中のみ。呼出元がCSをロックする。
    // Connection-scoped controls. The caller holds the station lock.
    virtual void disconnectUnlocked(const VehicleEV*) {}
    virtual bool pausedUnlocked(const VehicleEV*) const { return false; }
    virtual double batteryPowerForUnlocked(const VehicleEV*) const
    {
        return batteryPowerKW();
    }
    double batterySitePowerKW() const;
    double serviceTimeUnlocked(VehicleEV* ev) const;
    // 入力なしなら次車の待ち、指定時は対象車の給電時間を返す。
    // No requester means wait for a free port, otherwise return service time.
    double siteTimeUnlocked(VehicleEV* ev = nullptr, site_power::Load* trial = nullptr) const;

    double _sitePowerKW {std::numeric_limits<double>::infinity()};
    struct Allocation
    {
        VehicleEV* vehicle;
        double joules, seconds, acceptedJ;
    };
    std::vector<Allocation> _allocations;

    PowerBasis _powerBasis {PowerBasis::Battery};
    double _chargingEfficiency {1.0};

    // kW性能
    // 定格 [kW]（CSリストから定まる）
    // - 注意：充電器の定格を表す
    double _ratingPower {0};
    // 制御値 [kW]
    // - _ratingPower と同一
    // - 注意：CSの制御値を表す
    double _outPower {0};

    // 待機列
    // 充電中と充電前の両方を含む
    std::vector<VehicleEV*> _waitingLine;

    // 充電器 -- Normal/Fastで異なる

    // --------------------------------------------------

    // ロック保持中に使用。nullptr は空き口、車両指定なら接続中の口を探す。
    // Under the station lock, find a free port (nullptr) or the vehicle's current port.
    virtual ChargerBase* _findCharger(VehicleEV* vehicle) const = 0;
};


#endif

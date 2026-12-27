/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __CS_NODE_FAST_HPP__
#define __CS_NODE_FAST_HPP__

#include "CSNodeBase.hpp"
#include <atomic>
#include <memory>

class ChargerFast;
class CSWaitFeed;

/// 急速充電用CSノードのクラス [EV]

class CSNodeFast : public CSNodeBase{
public:
    CSNodeFast(const std::string& id, const std::string& type, RoadMap* parent);
    ~CSNodeFast();

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    // 収容台数を設定する
    void setCapacity(int capacity) override;
    // kW性能（定格）を設定する
    void setRatingPower(double ratingPower) override;
    // kW性能（制御値）を設定する
    void setOutPower(double outPower) override;

    // 全口の現在枠の平均価格 / Mean of prices()[0] over ports [as supplied]
    double priceForRouting() const override;

    // 新規到着車の推定待ち時間 [s]。給電不能なら正の無限大。
    // Estimated wait [s] for a new arrival, +infinity if unavailable.
    double estimatedWaitingTime() const override
    {
        return _estimatedWaitingTime.load();
    }
    CSWaitInformation waitingInformation(bool eligible, ulint nowMs) const override;

    // --------------------------------------------------
    // 急速充電特有のメソッド

    // 充電器・充電中車両のリストを返す
    const std::vector<VehicleEV*> chargingVehicles() const;

    // 急速充電器リストを返す
    // 並列行動中は chargingVehicles() で割当を読む。
    // During parallel actions, inspect assignments via chargingVehicles().
    const std::vector<ChargerFast*>& chargers() const;

    // 充電器を返す
    ChargerBase* charger(int cgrId) const override;

    // 車両行動の並列処理に入る前に更新する。
    // Refresh in the serial phase before parallel vehicle actions.
    void renewEstimatedWaitingTime() override;

protected:

    // --------------------------------------------------
    // 急速充電特有のメンバ変数

    // 急速充電器
    std::vector<ChargerFast*> _chargers{};

    // 当該ステップで共有する予測値 / Published wait for this step [s]
    std::atomic<double> _estimatedWaitingTime {0};
    std::unique_ptr<CSWaitFeed> _feed;
    void _publishWait(double seconds);

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    ChargerBase* _findCharger(VehicleEV* vehicle) const override;

};

#endif

/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __CS_NODE_FAST_HPP__
#define __CS_NODE_FAST_HPP__

#include "CSNodeBase.hpp"

class ChargerFast;

/// 急速充電用CSノードのクラス [EV]

class CSNodeFast : public CSNodeBase{
public:
    CSNodeFast(const std::string& id, const std::string& type, RoadMap* parent);
    ~CSNodeFast();

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    // 待機列から削除する
    void removeEV(VehicleEV* vehicle) override;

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
        return _estimatedWaitingTime;
    }

    // --------------------------------------------------
    // 急速充電特有のメソッド

    // 充電器・充電中車両のリストを返す
    const std::vector<VehicleEV*> chargingVehicles() const;

    // 急速充電器リストを返す
    // vector自体はconstだが、ポインタの示す先は書き換えられる
    const std::vector<ChargerFast*>& chargers() const;

    // 充電器を返す
    ChargerBase* charger(int cgrId) const override;

    /// @note 待機列（充電中を含む）を返す，考慮しない場合コメントアウト，
    // Router.cpp入れ替え後に，makeが必要
    std::vector<VehicleEV*> waitingVehicles() const {return _waitingLine;}

    // 車両行動の並列処理に入る前に更新する。
    // Refresh in the serial phase before parallel vehicle actions.
    void renewEstimatedWaitingTime() override;

protected:

    // --------------------------------------------------
    // 急速充電特有のメンバ変数

    // 急速充電器
    std::vector<ChargerFast*> _chargers{};

    // 当該ステップで共有する予測値 / Published wait for this step [s]
    double _estimatedWaitingTime {0};

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    // 充電器に車両を割り当てる
    // addEV(), removeEV() 内部で用いる
    void _assignEVIntoCharger() override;

};

#endif

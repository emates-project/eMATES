/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __CS_NODE_NORMAL_HPP__
#define __CS_NODE_NORMAL_HPP__

#include "CSNodeBase.hpp"
#include <limits>
#include <unordered_map>

class ChargerNormal;

/// 普通充電用CSノードのクラス [EV]

class CSNodeNormal : public CSNodeBase{
public:
    CSNodeNormal(const std::string& id, const std::string& type, RoadMap* parent);
    ~CSNodeNormal();

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    // 収容台数を設定する
    void setCapacity(int capacity) override;
    // kW性能（定格）を設定する
    void setRatingPower(double ratingPower) override;
    // 1台あたりの出力上限 [kW]。0 は停止。
    void setOutPower(double outPower) override;

    // 今回の接続だけに有効。未指定は共通値、明示した 0 kW は休止。
    // This connection only. An absent command uses the default, 0 kW pauses.
    bool setOutPower(const std::string& vehicleId, double kW);
    bool clearOutPower(const std::string& vehicleId);

    // 現在枠の価格 / Current price, prices()[0] [as supplied]
    double priceForRouting() const override;

    // --------------------------------------------------
    // 普通充電特有のメソッド

    // 充電器を返す
    // 引数はCSNodeFastと揃えるための措置。何を入れてもよい。
    ChargerBase* charger(int cgrId = 0) const override;

    // kW性能（定格）を返す
    double ratingPower() const;

protected:

    // --------------------------------------------------
    // 普通充電特有のメンバ変数

    // 普通充電器
    ChargerNormal* _charger {nullptr};

    // 指令なしでは定格を使用。定格変更時も元の指令を保持する。
    double _powerLimitKW {std::numeric_limits<double>::infinity()};

    // --------------------------------------------------
    // 基底クラスのオーバーライド

    ChargerBase* _findCharger(VehicleEV* vehicle) const override;

private:
    const VehicleEV* connectedEVUnlocked(const std::string& id) const;
    double batteryPowerForUnlocked(const VehicleEV* vehicle) const override;
    bool pausedUnlocked(const VehicleEV* vehicle) const override;
    void disconnectUnlocked(const VehicleEV* vehicle) override
    {
        _commandsKW.erase(vehicle);
    }
    std::unordered_map<const VehicleEV*, double> _commandsKW;

};

#endif


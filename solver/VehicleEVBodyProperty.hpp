/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __VEHICLE_EV_BODY_PROPERTY_HPP__
#define __VEHICLE_EV_BODY_PROPERTY_HPP__

#include "VehicleBodyProperty.hpp"
#include "EVChargingCurve.hpp"
#include <memory>

namespace ev_energy { struct Drivetrain; }

// EV用の車種属性 [EV]
struct VehicleEVBodyProperty : public VehicleBodyProperty
{
public:
    VehicleEVBodyProperty() = default;

    ~VehicleEVBodyProperty() override = default;

private:
    /// 重量[kg]（車体重量+乗員重量）
    double _bodyWeight {};
    /// 公称容量とSoC 0〜100%の利用可能容量 [J = Ws]
    double _nominalBatteryCapacityWs {};
    double _usableBatteryCapacityWs {};
    /// 全面投影面積[m2]
    double _frontalProjectedArea {};
    /// 空気抵抗係数 Cd
    double _coeffDrag {};
    /// 転がり摩擦係数 τ
    double _coeffRollingFriction {};
    /// 機械効率 η
    double _mechanicalLoss {};
    std::shared_ptr<const ev_energy::Drivetrain> _drivetrain;
    std::shared_ptr<const ev_energy::ChargingCurve> _chargingCurve;
    /// 最終減速比 G
    double _finalGearRatio {};

public:
    double bodyWeight() const
    {
      return _bodyWeight;
    }

    double nominalBatteryCapacityWs() const
    {
      return _nominalBatteryCapacityWs;
    }

    // All operational bounds and SoC fractions use the usable window.
    double batteryCapacityWs() const { return _usableBatteryCapacityWs; }

    double energyAtSOC(double fraction) const
    {
      return fraction * _usableBatteryCapacityWs;
    }

    double socForEnergy(double energyJ) const
    {
      return _usableBatteryCapacityWs > 0 ? energyJ / _usableBatteryCapacityWs : 0.0;
    }

    bool setUsableBatteryCapacityWs(double usableJ)
    {
      if (!(usableJ > 0 && usableJ <= _nominalBatteryCapacityWs)) return false;
      _usableBatteryCapacityWs = usableJ;
      return true;
    }

    double frontalProjectedArea() const
    {
      return _frontalProjectedArea;
    }

    double coeffDrag() const
    {
      return _coeffDrag;
    }

    double coeffRollingFriction() const
    {
      return _coeffRollingFriction;
    }

    double mechanicalLoss() const
    {
      return _mechanicalLoss;
    }

    const ev_energy::Drivetrain* drivetrain() const { return _drivetrain.get(); }

    void setDrivetrain(const std::shared_ptr<const ev_energy::Drivetrain>& spec)
    {
      _drivetrain = spec;
    }

    const ev_energy::ChargingCurve* chargingCurve() const { return _chargingCurve.get(); }

    void setChargingCurve(const std::shared_ptr<const ev_energy::ChargingCurve>& curve)
    {
      _chargingCurve = curve;
    }

    // 充電口の出力は効率換算・施設配分後の電池側 [kW]。
    // Battery-side port limit [kW] after conversion and any site allocation.
    double chargingPowerKW(double energyJ, double portKW) const
    {
      return ev_energy::acceptance(chargingCurve()).powerKW(batteryCapacityWs(), energyJ, portKW);
    }

    double nextChargingBoundaryJ(double energyJ) const
    {
      return ev_energy::acceptance(chargingCurve()).nextBoundaryJ(batteryCapacityWs(), energyJ);
    }

    double chargingDurationSeconds(double startJ, double targetJ, double portKW) const
    {
      return ev_energy::acceptance(chargingCurve()).integrate(
          batteryCapacityWs(), startJ, targetJ, portKW).seconds;
    }

    ev_energy::Charge chargeForSeconds(
        double startJ, double targetJ, double portKW, double seconds) const
    {
      return ev_energy::acceptance(chargingCurve()).integrate(
          batteryCapacityWs(), startJ, targetJ, portKW, seconds);
    }

    double finalGearRatio() const
    {
      return _finalGearRatio;
    }

    void setEVspec(
        double bodyWeight,
        double batteryCapacityWs,
        double frontalProjectedArea,
        double coeffDrag,
        double coeffRollingFriction,
        double mechanicalLoss,
        double finalGearRatio)
    {
      _bodyWeight = bodyWeight;
      _nominalBatteryCapacityWs = _usableBatteryCapacityWs = batteryCapacityWs;
      _frontalProjectedArea = frontalProjectedArea;
      _coeffDrag = coeffDrag;
      _coeffRollingFriction = coeffRollingFriction;
      _mechanicalLoss = mechanicalLoss;
      _drivetrain.reset();
      _chargingCurve.reset();
      _finalGearRatio = finalGearRatio;
    }

};

#endif //__VEHICLE_EV_BODY_PROPERTY_HPP__

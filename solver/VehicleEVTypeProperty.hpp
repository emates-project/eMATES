/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#ifndef __VEHICLE_EV_TYPE_PROPERTY_HPP__
#define __VEHICLE_EV_TYPE_PROPERTY_HPP__

#include "VehicleEVAuxiliary.hpp"
#include "VehicleTypeProperty.hpp"
#include <memory>

namespace ev_energy { struct Drivetrain; struct ChargingCurve; }

// EV用の車種属性 [EV]
struct VehicleEVTypeProperty : public VehicleTypeProperty
{
private:
    const double _nominalBatteryCapacityWs;
    const double _frontalProjectedArea;
    const double _coeffDrag;
    const double _coeffRollingFriction;
    const double _mechanicalLoss;
    const double _finalGearRatio;

public:
    double usableBatteryCapacityWs;
    ev_energy::AuxiliaryPower auxiliaryPower;
    std::shared_ptr<const ev_energy::Drivetrain> drivetrain;
    std::shared_ptr<const ev_energy::ChargingCurve> chargingCurve;

    VehicleEVTypeProperty(
        // VehicleTypeと共通
        VehicleType type, double bodyLength, double bodyWidth,
        double bodyHeight, double bodyWeight, int numCars,
        double maxAcceleration, double maxDeceleration,
        double bodyColorR, double bodyColorG, double bodyColorB,
        // VehicleEV用
        double batteryCapacityWs,
        double frontalProjectedArea,
        double coeffDrag,
        double coeffRollingFriction,
        double mechanicalLoss,
        double finalGearRatio)
        // VehicleTypeと共通
      : VehicleTypeProperty(
            type, bodyLength, bodyWidth,
            bodyHeight, bodyWeight, numCars,
            maxAcceleration, maxDeceleration,
            bodyColorR, bodyColorG, bodyColorB),
        // VehicleEV用
        _nominalBatteryCapacityWs(batteryCapacityWs),
        _frontalProjectedArea(frontalProjectedArea),
        _coeffDrag(coeffDrag),
        _coeffRollingFriction(coeffRollingFriction),
        _mechanicalLoss(mechanicalLoss),
        _finalGearRatio(finalGearRatio),
        usableBatteryCapacityWs(batteryCapacityWs) {};
    ~VehicleEVTypeProperty() override = default;

public:
    double nominalBatteryCapacityWs() const { return _nominalBatteryCapacityWs; }

    void getEVspec(
        double* pBodyWeight,
        double* pBatteryCapacityWs,
        double* pFrontalProjectedArea,
        double* pCoeffDrag,
        double* pCoeffRollingFriction,
        double* pMechanicalLoss,
        double* pFinalGearRatio) const
    {
        *pBodyWeight = _bodyWeight;
        *pBatteryCapacityWs = _nominalBatteryCapacityWs;
        *pFrontalProjectedArea = _frontalProjectedArea;
        *pCoeffDrag = _coeffDrag;
        *pCoeffRollingFriction = _coeffRollingFriction;
        *pMechanicalLoss = _mechanicalLoss;
        *pFinalGearRatio = _finalGearRatio;
    }
};

#endif

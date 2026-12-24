/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeBase.hpp"
#include "Vehicle.hpp"
#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVBodyProperty.hpp"

#include <AmuConverter.hpp>
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

using amu::converter::formatId;

////======================================================================
CSNodeBase::CSNodeBase(const std::string& id, const std::string& type, RoadMap* parent) : ODNode(id, type, parent)
{
  _integratedCharge = 0.0;

  _occupancy = 0;
  _servedEV = 0;

}

////======================================================================
void CSNodeBase::sumOccupancy()
{
    _occupancy += AppMates::getTimeManager().unit();
}

////======================================================================
long long CSNodeBase::occupancy() const
{
    return _occupancy;
}


////======================================================================
void CSNodeBase::sumCharge(double chargingValue)
{
    _instantaneousCharge += chargingValue;
}

////======================================================================
void CSNodeBase::initCharge()
{
    _instantaneousCharge = 0;
}

////======================================================================
double CSNodeBase::instantaneousCharge() const
{
    return _instantaneousCharge;
}

////======================================================================
void CSNodeBase::integrated(double instantaneousCharge)
{
    _integratedCharge += instantaneousCharge;
}

////======================================================================
double CSNodeBase::integratedCharge() const
{
    return _integratedCharge;
}

////======================================================================
void CSNodeBase::initIntegrated()
{
    _integratedCharge = 0.0;
}

////======================================================================
void CSNodeBase::addEV(VehicleEV* vehicle)
{
    _waitingLine.push_back(vehicle);
    vehicle->setWaiting(true);

    // 追加直後に充電すべきEVの指定
    _assignEVIntoCharger();
}

////======================================================================
int CSNodeBase::capacity() const
{
    return _capacity;
}

////======================================================================
double CSNodeBase::outPower() const
{
    return _outPower;
}

//======================================================================
double CSNodeBase::chargingTimeForRouting(VehicleEV* ev) const
{
    const double capacityJ
        = static_cast<const VehicleEVBodyProperty*>(ev->body())->batteryCapacityWs();
    // Use current energy until an arrival forecast is available. SOC() can
    // modify the battery, so take the energy directly from the requesting EV.
    return chargingDurationSeconds(
        capacityJ, ev->batteryRemain(), 0.8 * capacityJ, capacity() > 0 ? outPower() : 0.0);
}

//======================================================================
double CSNodeBase::chargingDurationSeconds(
    double capacityJ, double startJ, double targetJ, double powerKW)
{
    const double unavailable = std::numeric_limits<double>::infinity();
    if (!std::isfinite(capacityJ) || capacityJ <= 0 || !std::isfinite(startJ)
        || !std::isfinite(targetJ) || targetJ < 0 || targetJ > capacityJ)
    {
        return unavailable;
    }
    const double requiredJ = targetJ - std::max(0.0, startJ);
    if (requiredJ <= 0)
    {
        return 0.0;
    }
    const double powerW = powerKW * 1000.0;
    if (!std::isfinite(powerW) || powerW <= 0)
    {
        return unavailable;
    }
    return requiredJ / powerW;
}

////======================================================================
int CSNodeBase::servedEV() const
{
    return _servedEV;
}

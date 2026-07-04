/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeBase.hpp"
#include "Vehicle.hpp"
#include "AppMates.hpp"
#include "VehicleEV.hpp"

#include <AmuConverter.hpp>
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

////======================================================================
int CSNodeBase::servedEV() const
{
    return _servedEV;
}

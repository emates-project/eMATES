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
#include <cassert>
#include <cmath>
#include <cstddef>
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
    std::lock_guard<std::mutex> lock(_stationMutex);
    _occupancy += AppMates::getTimeManager().unit();
}

////======================================================================
long long CSNodeBase::occupancy() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _occupancy;
}


////======================================================================
void CSNodeBase::sumCharge(double chargingValue)
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    _instantaneousCharge += chargingValue;
}

////======================================================================
void CSNodeBase::initCharge()
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    _instantaneousCharge = 0;
}

////======================================================================
double CSNodeBase::instantaneousCharge() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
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
    std::lock_guard<std::mutex> lock(_stationMutex);
    if (!vehicle || std::find(_waitingLine.begin(), _waitingLine.end(), vehicle)
                        != _waitingLine.end())
    {
        return;
    }

    // 先頭から収容台数までが充電中。接続済みの他車には触れない。
    // Only the first capacity vehicles charge. Leave existing connections untouched.
    const bool connect = _capacity > 0 && _waitingLine.size() < static_cast<std::size_t>(_capacity);
    ChargerBase* port = connect ? _findCharger(nullptr) : nullptr;
    if (connect && (!port || !port->setVehicle(vehicle)))
    {
        assert(false && "Missing free charging port");
        return;
    }
    _waitingLine.push_back(vehicle);
    vehicle->enterCS(this, AppMates::getTimeManager().time());
    vehicle->setWaiting(true);
    if (connect)
    {
        vehicle->setChargingInCS(true);
    }
}

//======================================================================
void CSNodeBase::removeEV(VehicleEV* vehicle)
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    const auto it = std::find(_waitingLine.begin(), _waitingLine.end(), vehicle);
    if (it == _waitingLine.end())
    {
        return;
    }
    const bool connected = it - _waitingLine.begin() < _capacity;
    ChargerBase* port = connected ? _findCharger(vehicle) : nullptr;
    if (connected && (!port || !port->removeVehicle(vehicle)))
    {
        assert(false && "Missing assigned charging port");
        return;
    }
    _waitingLine.erase(it);
    vehicle->setChargingInCS(false);
    vehicle->setWaiting(false);
    if (!connected)
    {
        // 未接続のまま列を離れた車両は処理台数に含めない。
        // A vehicle leaving the queue before connection was not served.
        return;
    }
    ++_servedEV;
    if (_waitingLine.size() >= static_cast<std::size_t>(_capacity))
    {
        // 解放した口に先頭の待機車だけを割り当てる。
        // Promote only the first waiter into the port that was just released.
        VehicleEV* next = _waitingLine[_capacity - 1];
        if (!port->setVehicle(next))
        {
            assert(false && "Cannot assign released charging port");
            return;
        }
        next->setChargingInCS(true);
    }
}

//======================================================================
std::vector<VehicleEV*> CSNodeBase::waitingVehicles() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _waitingLine;
}

//======================================================================
bool CSNodeBase::applyChargingStep(VehicleEV* vehicle)
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    if (!vehicle || vehicle->location()->intersection() != this || !vehicle->isChargingInCS())
    {
        return false;
    }
    // 目標までの実受入量だけを交流側に換算し、未使用枠を損失に含めない。
    // Convert only accepted energy back to AC. Unused power is not a loss.
    const auto unitMs = AppMates::getTimeManager().unit();
    const auto& body = *static_cast<const VehicleEVBodyProperty*>(vehicle->body());
    const double targetJ = body.energyAtSOC(chargingTargetSOC());
    const double neededJ = std::max(0.0, targetJ - vehicle->batteryRemain());
    const double availableJ = batteryPowerKW() * unitMs; // kW × ms = J
    const double deliveredJ = vehicle->addBatteryRemain(std::min(neededJ, availableJ)).deltaJ;
    vehicle->setChargingEnergy(deliveredJ / _chargingEfficiency, deliveredJ);
    _instantaneousCharge += deliveredJ;
    _occupancy += unitMs;
    return vehicle->batteryRemain() >= targetJ;
}

//======================================================================
bool CSNodeBase::setChargingConversion(PowerBasis basis, double efficiency)
{
    if (!validEfficiency(efficiency)) return false;
    _powerBasis = basis;
    _chargingEfficiency = efficiency;
    return true;
}

//======================================================================
double CSNodeBase::batteryPowerKW() const
{
    const double limit = outPower();
    if (!std::isfinite(limit) || limit <= 0) return 0;
    return _powerBasis == PowerBasis::AC ? limit * _chargingEfficiency : limit;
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
    const auto& body = *static_cast<const VehicleEVBodyProperty*>(ev->body());
    // Use current energy until an arrival forecast is available.
    return chargingDurationSeconds(
        body.batteryCapacityWs(), ev->batteryRemain(), body.energyAtSOC(chargingTargetSOC()),
        capacity() > 0 ? batteryPowerKW() : 0.0);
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
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _servedEV;
}

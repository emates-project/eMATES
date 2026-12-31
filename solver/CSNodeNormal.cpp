/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeNormal.hpp"

#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "GVManager.hpp"
#include "Charger.hpp"
#include <algorithm>
#include <cmath>
#include <string>

using std::string;

//======================================================================
CSNodeNormal::CSNodeNormal(const string& id,
                const string& type,
                RoadMap* parent)
    : CSNodeBase(id, type, parent)
{
}

//======================================================================
CSNodeNormal::~CSNodeNormal()
{
    delete _charger;
}

////======================================================================
ChargerBase* CSNodeNormal::_findCharger(VehicleEV*) const
{
    // 普通CSでは全枠を1つの充電器で管理する。
    // A normal station manages all its slots in a single charger.
    return _charger;
}

////======================================================================
void CSNodeNormal::setCapacity(int capacity)
{
    _capacity = capacity;
    assert(_charger == nullptr);
    int timeSlots = AppMates::getGVManager().getNumeric("EV_COMM_PREDICTION_TIME_SLOT");
    _charger = new ChargerNormal(0, capacity, timeSlots);

}

//======================================================================
void CSNodeNormal::setRatingPower(double ratingPower)
{
    // Capacity limits simultaneous users. Power is per EV.
    _ratingPower = std::isfinite(ratingPower) ? std::max(0.0, ratingPower) : 0.0;
    _outPower = std::min(_ratingPower, _powerLimitKW);
}

//======================================================================
void CSNodeNormal::setOutPower(double outPower)
{
    _powerLimitKW = std::isfinite(outPower) ? std::max(0.0, outPower) : 0.0;
    _outPower = std::min(_ratingPower, _powerLimitKW);
}

//======================================================================
const VehicleEV* CSNodeNormal::connectedEVUnlocked(const string& id) const
{
    if (!_charger || id.empty()) return nullptr;
    const VehicleEV* match = nullptr;
    for (const auto* ev : _charger->vehicles())
    {
        if (ev->id() != id) continue;
        if (match) return nullptr; // 曖昧なIDを拒否 / Ambiguous ID
        match = ev;
    }
    return match;
}

bool CSNodeNormal::setOutPower(const string& vehicleId, double kW)
{
    if (!std::isfinite(kW) || kW < 0) return false;
    std::lock_guard<std::mutex> lock(_stationMutex);
    const auto* ev = connectedEVUnlocked(vehicleId);
    if (!ev) return false;
    _commandsKW[ev] = kW;
    return true;
}

bool CSNodeNormal::clearOutPower(const string& vehicleId)
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    const auto* ev = connectedEVUnlocked(vehicleId);
    if (!ev) return false;
    _commandsKW.erase(ev);
    return true;
}

double CSNodeNormal::batteryPowerForUnlocked(const VehicleEV* ev) const
{
    const auto command = _commandsKW.find(ev);
    if (command == _commandsKW.end()) return batteryPowerKW();
    const double kW = std::min(std::min(_ratingPower, command->second), _sitePowerKW);
    return _powerBasis == PowerBasis::AC ? kW * _chargingEfficiency : kW;
}

bool CSNodeNormal::pausedUnlocked(const VehicleEV* ev) const
{
    const auto command = _commandsKW.find(ev);
    return command != _commandsKW.end() && command->second == 0;
}

//======================================================================
double CSNodeNormal::priceForRouting() const
{
    return _charger->prices()[0];
}

//======================================================================
ChargerBase* CSNodeNormal::charger(int) const
{
  return _charger;
}

//======================================================================
double CSNodeNormal::ratingPower() const
{
    return _ratingPower;
}


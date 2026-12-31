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
bool CSNodeBase::hasAdmissionSpace() const
{
    if (!hasAdmissionLimit()) return true;
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _waitingLine.size() < admissionLimit();
}

//======================================================================
CSNodeBase::Admission CSNodeBase::addEV(VehicleEV* vehicle)
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    if (!vehicle || std::find(_waitingLine.begin(), _waitingLine.end(), vehicle)
                        != _waitingLine.end())
    {
        return Admission::Invalid;
    }
    const auto& plan = vehicle->chargingQuantity();
    if (plan.enabled && vehicle->targetCS() == this
        && (!plan.feasible || !availableForCharging() || vehicle->batteryRemain() >= plan.targetJ))
        return Admission::Skipped;
    if (_waitingLine.size() >= admissionLimit()) return Admission::Full;

    // 先頭から収容台数までが充電中。接続済みの他車には触れない。
    // Only the first capacity vehicles charge. Leave existing connections untouched.
    const bool connect = _capacity > 0 && _waitingLine.size() < static_cast<std::size_t>(_capacity);
    ChargerBase* port = connect ? _findCharger(nullptr) : nullptr;
    if (connect && (!port || !port->setVehicle(vehicle)))
    {
        assert(false && "Missing free charging port");
        return Admission::Invalid;
    }
    _waitingLine.push_back(vehicle);
    vehicle->enterCS(this, AppMates::getTimeManager().time());
    vehicle->setWaiting(true);
    if (connect)
    {
        vehicle->setChargingInCS(true);
    }
    return Admission::Accepted;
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
    auto* session = vehicle->quantitySession(this);
    const double targetJ = session ? session->plan.targetJ : body.energyAtSOC(chargingTargetSOC());
    const double startJ = vehicle->batteryRemain();
    const double powerKW = batteryPowerKW();
    const double budgetJ = session ? session->remainingBudgetJ(_chargingEfficiency)
                                   : std::numeric_limits<double>::infinity();
    const double seconds = session ? std::min(unitMs / 1000.0, session->remainingSeconds())
                                   : unitMs / 1000.0;
    const auto step = body.chargeForSeconds(
        startJ, std::min(targetJ, startJ + budgetJ), powerKW, seconds);
    const double deliveredJ = vehicle->applyStationEnergy(step.joules, _chargingEfficiency);
    _instantaneousCharge += deliveredJ;
    _occupancy += unitMs;
    if (session)
    {
        session->acceptedJ += deliveredJ;
        session->billedKWh += vehicle->lastChargingEnergy().inputJ / charging_quantity::kWh;
        if (session->plan.pricePerKWh > 0 && session->plan.budgetYen > 0)
            session->billedKWh = std::min(session->billedKWh,
                session->plan.budgetYen / session->plan.pricePerKWh);
        if (std::isfinite(step.seconds)) session->seconds += step.seconds;
        if (vehicle->batteryRemain() >= targetJ) session->reason = "target";
        else if (!(powerKW > 0)) session->reason = "power_unavailable";
        else if (session->remainingSeconds() <= 1e-8) session->reason = "time_limit";
        else if (budgetJ <= deliveredJ + 1e-7) session->reason = "budget";
        else return false;
        return true;
    }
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
    // 待ち行列の解放予測には確定した希望量と残り上限を使う。
    // Queue release follows the confirmed request and unused limits at this port.
    const auto* session = ev->quantitySession(this);
    const double startJ = ev->batteryRemain();
    const double targetJ = session
        ? std::min(session->plan.targetJ, startJ + session->remainingBudgetJ(_chargingEfficiency))
        : body.energyAtSOC(chargingTargetSOC());
    const double seconds = body.chargingDurationSeconds(
        startJ, targetJ, capacity() > 0 ? batteryPowerKW() : 0.0);
    return session && std::isfinite(seconds) ? std::min(seconds, session->remainingSeconds())
                                             : seconds;
}

//======================================================================
double CSNodeBase::chargingDurationSeconds(
    double capacityJ, double startJ, double targetJ, double powerKW)
{
    return ev_energy::acceptance(nullptr).integrate(capacityJ, startJ, targetJ, powerKW).seconds;
}

////======================================================================
int CSNodeBase::servedEV() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _servedEV;
}

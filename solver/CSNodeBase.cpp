/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeBase.hpp"
#include "Vehicle.hpp"
#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVBodyProperty.hpp"
#include "SiteCharging.hpp"
#include "GVManager.hpp"

#include <AmuConverter.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>

using amu::converter::formatId;

namespace
{
    site_power::Load chargingLoad(VehicleEV* ev, const CSNodeBase* station, double portKW)
    {
        const auto* body = static_cast<const VehicleEVBodyProperty*>(ev->body());
        const auto* session = ev->quantitySession(station);
        const double start = ev->batteryRemain();
        const double target = session
            ? std::min(session->plan.targetJ, start + session->remainingBudgetJ(station->chargingEfficiency()))
            : body->energyAtSOC(CSNodeBase::chargingTargetSOC());
        return {ev_energy::acceptance(body->chargingCurve()), body->batteryCapacityWs(),
                start, target, portKW, session ? session->remainingSeconds()
                                               : std::numeric_limits<double>::infinity(),
                start, 0};
    }
}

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
    _allocations.clear();
    if (!std::isfinite(_sitePowerKW) || _waitingLine.empty()) return;

    // 並列行動前の接続車だけに配分。途中の入庫や繰上げは次の刻みから。
    // Freeze connections before parallel actions. New admissions start next tick.
    const auto n = std::min(_waitingLine.size(), static_cast<std::size_t>(_capacity));
    std::vector<site_power::Load> loads;
    loads.reserve(n);
    std::vector<site_power::Load*> connected;
    for (std::size_t i = 0; i < n; ++i)
    {
        auto* ev = _waitingLine[i];
        // 入庫・繰上げの刻みは割当対象外。最初の配分時に重ねて待たない。
        // Admission and promotion already wait for this snapshot. Consume
        // the first allocation without a second one-tick connection delay.
        ev->setSwapTime(0);
        loads.push_back(chargingLoad(ev, this, batteryPowerForUnlocked(ev)));
        connected.push_back(&loads.back());
    }
    double remaining = AppMates::getTimeManager().unit() / 1000.;
    while (remaining > 0)
    {
        const double dt = site_power::advance(connected, batterySitePowerKW(), remaining);
        if (!(dt > 0)) break;
        remaining -= dt;
    }
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto& load = loads[i];
        _allocations.push_back({_waitingLine[i], load.energyJ - load.startJ, load.seconds, 0});
    }
}

////======================================================================
double CSNodeBase::instantaneousCharge() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    // 給電を実際に適用した分だけ、実行順に依存せず集計する。
    // Sum only accepted deliveries in snapshot order, independent of thread order.
    double joules = _instantaneousCharge;
    for (const auto& slot : _allocations) joules += slot.acceptedJ;
    return joules;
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
    for (auto& slot : _allocations)
        if (slot.vehicle == vehicle) slot.vehicle = nullptr;
    if (connected) disconnectUnlocked(vehicle);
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
std::size_t CSNodeBase::onSiteCount() const
{
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _waitingLine.size();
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
    const double powerKW = batteryPowerForUnlocked(vehicle);
    const double budgetJ = session ? session->remainingBudgetJ(_chargingEfficiency)
                                   : std::numeric_limits<double>::infinity();
    const double seconds = session ? std::min(unitMs / 1000.0, session->remainingSeconds())
                                   : unitMs / 1000.0;
    Allocation* slot = nullptr;
    if (std::isfinite(_sitePowerKW))
    {
        for (auto& entry : _allocations)
            if (entry.vehicle == vehicle) { slot = &entry; break; }
        if (!slot) return false;
        slot->vehicle = nullptr; // 一回限り / consume once
    }
    const auto step = slot ? ev_energy::Charge{slot->joules, slot->seconds}
        : body.chargeForSeconds(startJ, std::min(targetJ, startJ + budgetJ), powerKW, seconds);
    const double deliveredJ = vehicle->applyStationEnergy(step.joules, _chargingEfficiency);
    if (slot) slot->acceptedJ = deliveredJ;
    else _instantaneousCharge += deliveredJ;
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
        else if (!(powerKW > 0) && (slot || pausedUnlocked(vehicle))) return false; // 休止中 / paused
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
bool CSNodeBase::setSitePowerKW(double value)
{
    if (!(value >= 0) || !std::isfinite(value * 1000)) return false;
    _sitePowerKW = value;
    return true;
}

double CSNodeBase::batterySitePowerKW() const
{
    return _powerBasis == PowerBasis::AC ? _sitePowerKW * _chargingEfficiency : _sitePowerKW;
}

double CSNodeBase::batteryPowerKW() const
{
    const double limit = std::min(outPower(), _sitePowerKW);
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
    std::lock_guard<std::mutex> lock(_stationMutex);
    return serviceTimeUnlocked(ev);
}

ev_energy::Charge CSNodeBase::arrivalCharge(
    const VehicleEVBodyProperty& body, double startJ, double targetJ, double seconds) const
{
    // 配信が遅れる場合に、未公開の接続状況を給電時間から漏らさない。
    // Do not leak live occupancy through service times in delayed-information mode.
    if (!std::isfinite(_sitePowerKW) || AppMates::getGVManager().getFlag("FLAG_DELAYED_CS_WAIT_INFO"))
        return body.chargeForSeconds(startJ, targetJ, batteryPowerKW(), seconds);
    if (targetJ <= startJ || seconds == 0) return {0, 0};
    site_power::Load trial {ev_energy::acceptance(body.chargingCurve()), body.batteryCapacityWs(),
                            startJ, targetJ, batteryPowerKW(), seconds, startJ, 0};
    std::lock_guard<std::mutex> lock(_stationMutex);
    const double elapsed = siteTimeUnlocked(nullptr, &trial);
    return {trial.energyJ - startJ, elapsed};
}

double CSNodeBase::siteTimeUnlocked(VehicleEV* ev, site_power::Load* trial) const
{
    std::vector<site_power::Load> jobs;
    std::size_t index = _waitingLine.size();
    for (auto* current : _waitingLine)
    {
        if (current == ev) index = jobs.size();
        jobs.push_back(chargingLoad(current, this, batteryPowerForUnlocked(current)));
    }
    if (trial)
        jobs.push_back(*trial);
    else if (ev && index == jobs.size())
        jobs.push_back(chargingLoad(ev, this, batteryPowerForUnlocked(ev)));
    const double elapsed = site_power::predict(jobs, index, _capacity, batterySitePowerKW(),
                                              AppMates::getTimeManager().unit() / 1000.);
    if (trial) trial->energyJ = jobs[index].energyJ;
    return elapsed;
}

double CSNodeBase::serviceTimeUnlocked(VehicleEV* ev) const
{
    if (std::isfinite(_sitePowerKW)
        && (!AppMates::getGVManager().getFlag("FLAG_DELAYED_CS_WAIT_INFO")
            || std::find(_waitingLine.begin(), _waitingLine.end(), ev) != _waitingLine.end()))
        return siteTimeUnlocked(ev);
    const auto& body = *static_cast<const VehicleEVBodyProperty*>(ev->body());
    // 待ち行列の解放予測には確定した希望量と残り上限を使う。
    // Queue release follows the confirmed request and unused limits at this port.
    const auto* session = ev->quantitySession(this);
    const double startJ = ev->batteryRemain();
    const double targetJ = session
        ? std::min(session->plan.targetJ, startJ + session->remainingBudgetJ(_chargingEfficiency))
        : body.energyAtSOC(chargingTargetSOC());
    const double seconds = body.chargingDurationSeconds(
        startJ, targetJ, capacity() > 0 ? batteryPowerForUnlocked(ev) : 0.0);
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

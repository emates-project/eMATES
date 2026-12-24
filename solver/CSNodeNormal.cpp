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
#include <vector>

using std::vector;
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
void CSNodeNormal::_assignEVIntoCharger()
{
    vector<VehicleEV*>::iterator itr = _waitingLine.begin();
    for (int i = 0; i < _capacity; i++)
    {
        if (itr == _waitingLine.end())
        {
            break;
        }

        _charger->setVehicle(*itr);

        (*itr)->setChargingInCS(true);
        itr++;
    }
}

////======================================================================
void CSNodeNormal::removeEV(VehicleEV* vehicle)
{
    // remove対象EVを限定
    auto itr = find(_waitingLine.begin(), _waitingLine.end(), vehicle);
    // 車両が見つからなければ終了
    if (itr == _waitingLine.end())
    {
        return;
    }

    // 車両が見つかった場合
    // 充電器内の当該車両削除
    _charger->removeVehicle(*itr);

    (*itr)->setWaiting(false);
    _waitingLine.erase(itr);

    _servedEV++;

    // 削除直後にも充電すべきEVの指定
    if (_waitingLine.size() != 0)
    {
        _assignEVIntoCharger();
    }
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


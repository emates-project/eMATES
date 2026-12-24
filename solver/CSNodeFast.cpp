/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeFast.hpp"

#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "GVManager.hpp"
#include "Charger.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using std::vector;
using std::string;

//======================================================================
CSNodeFast::CSNodeFast(const string& id,
               const string& type,
               RoadMap* parent)
    : CSNodeBase(id, type, parent)
{
}

//======================================================================
CSNodeFast::~CSNodeFast()
{
    for (auto* charger : _chargers)
    {
      delete charger;
    }
}

////======================================================================
void CSNodeFast::_assignEVIntoCharger()
{
    vector<VehicleEV*>::iterator itr = _waitingLine.begin();

    for (int i = 0; i < _capacity; i++)
    {

        if (itr == _waitingLine.end())
        {
            break;
        }

        // 充電器に登録済か確認
        auto itrCgr = find_if(_chargers.begin(), _chargers.end(),
                [itr](ChargerFast* cgr){ return cgr->vehicle() == *itr;});

        // 未登録の場合、空きを探して登録
        if (itrCgr == _chargers.end())
        {
            auto itrNull = find_if(_chargers.begin(), _chargers.end(),
                    [itr](ChargerFast* cgr){ return ! cgr->isFull();});
            assert(itrNull != _chargers.end());
            (*itrNull)->setVehicle(*itr);
        }

        (*itr)->setChargingInCS(true);
        itr++;
    }
}

////======================================================================
void CSNodeFast::removeEV(VehicleEV* vehicle)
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
    auto itrCgr = find_if(_chargers.begin(), _chargers.end(),
            [vehicle](ChargerFast* cgr){ return cgr->vehicle() == vehicle;});
    assert(itrCgr != _chargers.end());
    (*itrCgr)->removeVehicle(*itr);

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
const vector<VehicleEV*> CSNodeFast::chargingVehicles() const
{
  vector<VehicleEV*> v{};
  for(ChargerFast* cgr : _chargers)
  {
    v.push_back(cgr->vehicle());
  }
  return v;
}

////======================================================================
const vector<ChargerFast*>& CSNodeFast::chargers() const
{
  return _chargers;
}

////======================================================================
ChargerBase* CSNodeFast::charger(int cgrId) const
{
  return _chargers.at(cgrId);
}

////======================================================================
void CSNodeFast::renewEstimatedWaitingTime()
{
    const auto ports = _chargers.size();
    if (ports == 0 || !std::isfinite(outPower()) || outPower() <= 0)
    {
        _estimatedWaitingTime = std::numeric_limits<double>::infinity();
        return;
    }
    if (_waitingLine.size() < ports)
    {
        _estimatedWaitingTime = 0.0;
        return;
    }

    // 充電中の各口が今から何秒後に空くかを求める。実際の割当は変更しない。
    // Predict seconds until each port is free without modifying assignments.
    vector<double> release;
    release.reserve(ports);
    for (auto* port : _chargers)
    {
        auto* ev = port->vehicle();
        release.push_back(ev ? chargingTimeForRouting(ev) : 0.0);
    }

    // _assignEVIntoCharger が列の先頭から口数分を割り当てる。
    // Assign only the remaining FIFO waiters to the earliest available port.
    const std::greater<double> earliest;
    std::make_heap(release.begin(), release.end(), earliest);
    for (auto i = ports; i < _waitingLine.size(); ++i)
    {
        std::pop_heap(release.begin(), release.end(), earliest);
        release.back() += chargingTimeForRouting(_waitingLine[i]);
        std::push_heap(release.begin(), release.end(), earliest);
    }
    _estimatedWaitingTime = release.front();
}

////======================================================================
void CSNodeFast::setCapacity(int capacity)
{
    _capacity = capacity;

    assert(_chargers.empty());
    int timeSlots = AppMates::getGVManager().getNumeric("EV_COMM_PREDICTION_TIME_SLOT");
    for (int i=0; i<capacity; i++)
    {
        _chargers.emplace_back(new ChargerFast(i, timeSlots));
    }
}

//======================================================================
void CSNodeFast::setRatingPower(double ratingPower)
{
    _ratingPower = ratingPower;
    // 定格と同時に制御値も書き換える
    _outPower    = ratingPower;
}

//======================================================================
void CSNodeFast::setOutPower(double outPower)
{
    _outPower = std::min(_ratingPower, outPower);
}

//======================================================================
double CSNodeFast::priceForRouting() const
{
    double price {0};
    // CSに複数の急速充電器がある場合、平均価格とする
    for (ChargerFast* cgr : _chargers)
    {
        price += cgr->prices()[0];
    }
    price /= static_cast<double>(_chargers.size());
    return price;
}


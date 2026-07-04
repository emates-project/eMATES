/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeFast.hpp"

#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVBodyProperty.hpp"
#include "GVManager.hpp"
#include "Charger.hpp"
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
    using std::cout;
    using std::endl;
    int size = _waitingLine.size();
    // 初期化
    _estimatedWaitingTime = 0;

    // CSが満車でなければ待ち時間はゼロ
    if (size < _capacity)
    {
        return;
    }

    // 終了判定にsizeをそのまま用いると、余分に推定待ち時間が加算されてしまう。
    int realSize = size - _capacity + 1;

    assert(realSize > 0);
    // TODO indexあってる？ capacity分差し引くとしても、iを先頭から回したら、充電中車両が抽出されてしまうのでは？
    for (int i = 0; i < realSize; i++)
    {
        VehicleEV* ev = _waitingLine[i];
        double batteryCapacityWs
            = static_cast<const VehicleEVBodyProperty*>(ev->body())
            ->batteryCapacityWs(); // [Ws]
        double requiredPowerWs = (0.8 - ev->SOC()) * batteryCapacityWs; // [Ws]
        double outPowerWs = (_outPower * 1000) * (AppMates::getTimeManager().unit() / 1000.0); // [Ws]
        _estimatedWaitingTime += requiredPowerWs / outPowerWs;
    }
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
double CSNodeFast::chargingTimeForRouting(VehicleEV* ev) const
{
    // CSの待機列を考慮した充電待ち時間算出
    // 出力制御はCS単位であり、現時点でcharger単位で与えることはできない
    // したがって、ここではoutPowerとchargerの基数（=capacity）の積を利用する
    double requiredPowerWs = 0;
    for(VehicleEV* ev2 : _waitingLine){
        double batteryCapacityWs
            = static_cast<const VehicleEVBodyProperty*>(ev2->body())
            ->batteryCapacityWs();
        requiredPowerWs += (0.8 - ev2->SOC()) * batteryCapacityWs;
    }
    double outPowerW = _outPower * 1000.0 * capacity();

    return requiredPowerWs / outPowerW;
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


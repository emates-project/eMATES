/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "CSNodeFast.hpp"

#include "AppMates.hpp"
#include "VehicleEV.hpp"
#include "GVManager.hpp"
#include "TimeManager.hpp"
#include "Charger.hpp"
#include <algorithm>
#include <cmath>
#include <deque>
#include <functional>
#include <limits>
#include <string>
#include <vector>

using std::vector;
using std::string;

// 未配信の観測値と直近の配信済み観測値だけを保持する。
// Retain pending observations and only the most recently delivered report.
class CSWaitFeed
{
    using Status = CSWaitInformation::Status;
    using Millis = std::uint64_t;
    const Millis _period, _delay, _age;
    const double _fallback;
    std::deque<CSWaitInformation> _reports;

public:
    explicit CSWaitFeed(const GVManager& gv)
        : _period(gv.getNumeric("CS_WAIT_OBSERVATION_INTERVAL_MS")),
          _delay(gv.getNumeric("CS_WAIT_DELIVERY_DELAY_MS")),
          _age(gv.getNumeric("CS_WAIT_MAX_AGE_MS")),
          _fallback(gv.getNumeric("CS_WAIT_FALLBACK_SECONDS")) {}

    void publish(Millis now, double seconds)
    {
        if (!_reports.empty() && now < _reports.back().observationMs) _reports.clear();
        while (_reports.size() > 1 && _reports[1].deliveryMs <= now) _reports.pop_front();
        if (!_reports.empty())
        {
            const auto last = _reports.back().observationMs;
            if (now == last) _reports.pop_back();
            else if (_period && now / _period == last / _period) return;
        }
        // 配信時刻の加算はシミュレーション時計より広い型で行う。
        // Widen before addition so a long delay cannot wrap around the simulation clock.
        _reports.push_back({Status::Delivered, seconds, now, now + _delay});
        while (_reports.size() > 1 && _reports[1].deliveryMs <= now) _reports.pop_front();
    }

    CSWaitInformation read(bool eligible, Millis now) const
    {
        if (!eligible) return {Status::Uninformed, _fallback, 0, 0};
        if (_reports.empty()) return {Status::NoObservation, _fallback, 0, 0};
        const auto next = std::upper_bound(_reports.begin(), _reports.end(), now,
            [](Millis t, const CSWaitInformation& report) { return t < report.deliveryMs; });
        if (next == _reports.begin()) return {Status::Pending, _fallback, 0, 0};
        auto report = *std::prev(next);
        if (_age && now - report.observationMs > _age) report.status = Status::Expired;
        else if (!std::isfinite(report.seconds)) report.status = Status::Unavailable;
        else return report;
        report.seconds = _fallback;
        return report;
    }
};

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
ChargerBase* CSNodeFast::_findCharger(VehicleEV* vehicle) const
{
    const auto it = std::find_if(_chargers.begin(), _chargers.end(),
        [vehicle](ChargerFast* port) { return port->vehicle() == vehicle; });
    return it == _chargers.end() ? nullptr : *it;
}

////======================================================================
const vector<VehicleEV*> CSNodeFast::chargingVehicles() const
{
  std::lock_guard<std::mutex> lock(_stationMutex);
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
void CSNodeFast::_publishWait(double seconds)
{
    _estimatedWaitingTime = seconds;
    if (_feed) _feed->publish(AppMates::getTimeManager().time(), seconds);
}

CSWaitInformation CSNodeFast::waitingInformation(bool eligible, ulint nowMs) const
{
    if (!_feed) return CSNodeBase::waitingInformation(eligible, nowMs);
    std::lock_guard<std::mutex> lock(_stationMutex);
    return _feed->read(eligible, nowMs);
}

void CSNodeFast::renewEstimatedWaitingTime()
{
    // 行動完了後、同じ時点の充電口と列から秒数だけを公開する。
    // Between action phases, publish only seconds from one consistent set of ports and queue.
    std::lock_guard<std::mutex> lock(_stationMutex);
    const auto ports = _chargers.size();
    if (ports == 0 || batteryPowerKW() <= 0)
    {
        _publishWait(std::numeric_limits<double>::infinity());
        return;
    }
    if (_waitingLine.size() < ports)
    {
        _publishWait(0.0);
        return;
    }

    if (std::isfinite(sitePowerKW()))
    {
        _publishWait(siteTimeUnlocked());
        return;
    }

    // 充電中の各口が今から何秒後に空くかを求める。実際の割当は変更しない。
    // Predict seconds until each port is free without modifying assignments.
    vector<double> release;
    release.reserve(ports);
    for (auto* port : _chargers)
    {
        auto* ev = port->vehicle();
        release.push_back(ev ? serviceTimeUnlocked(ev) : 0.0);
    }

    // 列の先頭から口数分は接続済み。残りの待機車を先着順に割り当てる。
    // Assign only the remaining FIFO waiters to the earliest available port.
    const std::greater<double> earliest;
    std::make_heap(release.begin(), release.end(), earliest);
    for (auto i = ports; i < _waitingLine.size(); ++i)
    {
        std::pop_heap(release.begin(), release.end(), earliest);
        release.back() += serviceTimeUnlocked(_waitingLine[i]);
        std::push_heap(release.begin(), release.end(), earliest);
    }
    _publishWait(release.front());
}

////======================================================================
void CSNodeFast::setCapacity(int capacity)
{
    _capacity = capacity;

    assert(_chargers.empty());
    auto& gv = AppMates::getGVManager();
    if (gv.getFlag("FLAG_DELAYED_CS_WAIT_INFO")) _feed.reset(new CSWaitFeed(gv));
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


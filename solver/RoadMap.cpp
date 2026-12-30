/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RoadMap.cpp
 */
#include "RoadMap.hpp"
#include "AppMates.hpp"
#include "CSNodeFast.hpp"
#include "CSNodeNormal.hpp"
#include "CustomMessage.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LaneBundle.hpp"
#include "ObjectManager.hpp"
#include "ODNode.hpp"
#include "Section.hpp"
#include "Signal.hpp"
#include "SubLaneBundle.hpp"
#include "VehicleEV.hpp"
#include "VehicleActor.hpp"
#include "io/VehicleTripWriter.hpp"
#include <AmuPoint.hpp>
#include <algorithm>
#include <cassert>
#include <fstream>
#include <iostream>
#include <typeinfo>
#include <unordered_set>

using namespace std;
using namespace amu::geometry;

//======================================================================
RoadMap::RoadMap()
{
    _intersections.clear();
    _sections.clear();
    _odNodes.clear();
    _usedLaneBundles.clear();
    _usedODNodes.clear();
    _signals.clear();
#ifdef _OPENMP
    omp_init_lock(&_lock);
#endif //_OPENMP
}

//======================================================================
RoadMap::~RoadMap()
{
    for (auto itr : _intersections)
    {
        delete itr.second;
    }
    _intersections.clear();

    for (auto itr : _sections)
    {
        delete itr.second;
    }
    _sections.clear();

    for (auto itr : _signals)
    {
        delete itr.second;
    }
    _signals.clear();

#ifdef _OPENMP
    omp_init_lock(&_lock);
#endif //_OPENMP
}

//======================================================================
void RoadMap::addIntersection(Intersection* ptInter)
{
    // 同一の識別番号がないか検査し，重複がなければ追加する
    // Check for the same ID number and add if there is no duplication
    string id = ptInter->id();
    if (_intersections.find(id) == _intersections.end())
    {
        _intersections.insert(make_pair(id, ptInter));
        _laneBundles.emplace_back(ptInter);
    }
    else
    {
        cerr << "WARNING: Intersection[" << id << "] is duplicated." << endl;
    }
    ODNode* odNode = dynamic_cast<ODNode*>(ptInter);
    if (odNode)
    {
        _odNodes.emplace_back(odNode);
    }
    // [EV]
    CSNodeBase* csNode = dynamic_cast<CSNodeBase*>(ptInter);
    if (csNode)
    {
        _csNodes.emplace_back(csNode);

        CSNodeFast* csNodeFast = dynamic_cast<CSNodeFast*>(ptInter);
        if (csNodeFast)
        {
            _csNodesFast.emplace_back(csNode);
        }
    }
}

//======================================================================
void RoadMap::addSection(Section* ptSection)
{
    // 同一の識別番号がないか検査し，重複がなければ追加する
    // Check for the same ID number and add if there is no duplication
    string id = ptSection->id();
    if (_sections.find(id) == _sections.end())
    {
        _sections.insert(make_pair(id, ptSection));
        _laneBundles.emplace_back(ptSection);
    }
    else
    {
        cerr << "WARNING: Section[" << id << "] is duplicated." << endl;
    }
}

//======================================================================
void RoadMap::addSignal(Signal* ptSignal)
{
    // 同一の識別番号がないか検査し，重複がなければ追加する
    // Check for the same ID number and add if there is no duplication
    string id = ptSignal->id();
    if (_signals.find(id) == _signals.end())
    {
        _signals[id] = ptSignal;
    }
    else
    {
        cout << "WARNING: Signal[" << id << "] is duplicated." << endl;
    }
}

//======================================================================
void RoadMap::addUnsignalizedIntersection(Intersection* ptInter)
{
    _unsignalizedIntersections.emplace_back(ptInter);
}

//======================================================================
bool RoadMap::hasUnsignalizedIntersection(Intersection* ptInter) const
{
    auto itr = find(
        _unsignalizedIntersections.begin(), //
        _unsignalizedIntersections.end(),   //
        ptInter);
    if (itr == _unsignalizedIntersections.end())
    {
        return false;
    }
    return true;
}

//======================================================================
void RoadMap::renewEstimatedWaitingTimeInCS()
{
    for (CSNodeBase* cs : _csNodesFast)
    {
        cs->renewEstimatedWaitingTime();
    }
}

//======================================================================
void RoadMap::renewRetainedAgentInformation()
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 自動車の処理
    // Car processing
#ifdef INCLUDE_VEHICLES
    /*
     * 各レーン束オブジェクトに含まれる _agents をクリアする必要がある
     * ため， renewAgentOrder はすべてのレーン束オブジェクトで実行する．
     *
     * renewAgentOrder runs on all lane bundle objects since it is
     * needed to clear _agents included each lane bundle object.
     */
    unsigned int bundleSize = _laneBundles.size();

#pragma omp parallel for schedule(guided)
    for (unsigned int i = 0; i < bundleSize; i++)
    {
        _laneBundles[i]->renewAgentOrder();
    }

    /*
     * _usedLaneBundles の更新
     *   同時書き込みを避けるためシングルスレッドで実行する
     *
     * Update _usedLaneBundles
     *   Run in single thread to avoid concurrent writes
     */
    _usedLaneBundles.clear();
    for (auto itr : _laneBundles)
    {
        // 更新後の空のレーン束には退出処理の対象もいない。
        // Empty bundles have no arrivals after the lane refresh.
        if (!itr->isUsed()) continue;
        _usedLaneBundles.push_back(itr);
        if (typeid(*itr) == typeid(ODNode)
            || typeid(*itr) == typeid(CSNodeFast) // [EV]
            || typeid(*itr) == typeid(CSNodeNormal)) // [EV]
        {
            _usedODNodes.push_back(dynamic_cast<ODNode*>(itr));
        }
    }
#endif //INCLUDE_VEHICLES

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 歩行者シミュレーション用の処理
    // Processing for pedestrian simulation
#ifdef INCLUDE_PEDESTRIANS
    for (auto itr : _intersections)
    {
        IntersectionPedExt* inter
            = const_cast<IntersectionPedExt*>(itr.second->pedExt());
        inter->renewPedestrianOrder();
        inter->renewOncomingVehicleOrder();
        inter->notifyLaneOfApproachingPedestrian();
    }
#endif //INCLUDE_PEDESTRIANS
}

//======================================================================
void RoadMap::deleteArrivedAgents()
{
    for (auto itr : _usedODNodes)
    {
        itr->deleteAgent();
    }
    _usedODNodes.clear();

#ifdef INCLUDE_PEDESTRIANS
    for (auto itr : _intersections)
    {
        const_cast<IntersectionPedExt*>(itr.second->pedExt())
            ->deleteFinishedPedestrians();
    }
#endif //INCLUDE_PEDESTRIANS
}

//======================================================================
void RoadMap::queueMotion(VehicleActor* actor)
{
#pragma omp critical(multiple_lane_motion)
    _queuedMotions.push_back(actor);
}

void RoadMap::finishQueuedMotions()
{
    // 完了順をワーカースレッドの到着順に依存させない。
    // Multiple simultaneous crossings must not depend on worker arrival order.
    if (_queuedMotions.size() > 1)
    {
        std::sort(_queuedMotions.begin(), _queuedMotions.end(),
                  [](const VehicleActor* a, const VehicleActor* b) {
                      return a->vehicle()->id() < b->vehicle()->id();
                  });
    }
    for (auto* actor : _queuedMotions) actor->finishMotion();
    _queuedMotions.clear();
}

//======================================================================
void RoadMap::addStrandedAgent(VehicleEV* vehicle)
{
#pragma omp critical(stopped_ev_queue)
    _strandedAgents.push_back(vehicle);
}

namespace
{
    void finishStoppedTrip(Vehicle* vehicle)
    {
        if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_TRIP_INFO"))
        {
            VehicleTripWriter::writeUnfinishedTrip(vehicle);
        }
        VehicleTripWriter::writeRouteObservation(vehicle, nullptr);
        AppMates::getObjectManager().deleteVehicle(vehicle);
    }

    // 削除時点の登録車線は、移動後の位置と一致するとは限らない。
    // Unlink from the lane that still owns the current step's entry.
    void removeStoppedEV(VehicleEV* vehicle, const Lane* registeredLane)
    {
        auto& agents = const_cast<Lane*>(registeredLane)->agents();
        const auto it = find(agents.begin(), agents.end(), vehicle);
        assert(it != agents.end());
        if (it != agents.end())
        {
            agents.erase(it);
        }
        finishStoppedTrip(vehicle);
    }
}

void RoadMap::queueInfeasibleTrip(VehicleEV* vehicle)
{
#pragma omp critical(stopped_ev_queue)
    _infeasibleTrips.push_back(vehicle);
}

void RoadMap::queueFailedTurn(Vehicle* vehicle)
{
#pragma omp critical(stopped_ev_queue)
    _failedTurns.push_back(vehicle);
}

void RoadMap::retireInfeasibleTrips()
{
    // 進入前の拒否と、流出後の再探索失敗で予約車線が異なる。
    // A failed recovery after exit can have a staged registration in
    // addition to the lane that owned the vehicle at the start of this tick.
    for (auto* vehicle : _failedTurns)
    {
        const auto* first = vehicle->actor()->firstCrossedLane();
        const auto* current = vehicle->location()->lane();
        if (first && first != current)
            const_cast<Lane*>(first)->removeRetiredAgents({vehicle});
        const_cast<Lane*>(current)->removeRetiredAgents({vehicle});
        finishStoppedTrip(vehicle);
    }
    _failedTurns.clear();
    // 出庫を断念した車は構内、それ以外は位置更新前の交差点車線にいる。
    // A cancelled departure still occupies its station lane. Other failures
    // have advanced the location but still belong to the previous lane.
    for (auto* vehicle : _infeasibleTrips)
    {
        const auto* location = vehicle->location();
        if (!location->intersection() && !location->prevLane())
        {
            // 発生直後は最初の車線の仮登録だけがある。前車線はまだない。
            // At generation putAgent has only staged the EV on its first lane.
            const_cast<Lane*>(location->lane())->removeRetiredAgents({vehicle});
            finishStoppedTrip(vehicle);
            continue;
        }
        // 登録元は最初の車線。prevLane は最後の境界で更新される。
        // After several crossings prevLane no longer owns this step's entry.
        const auto* first = vehicle->actor()->firstCrossedLane();
        removeStoppedEV(vehicle, first ? first : location->lane());
    }
    _isolatedTripCount += _infeasibleTrips.size();
    _infeasibleTrips.clear();
}

//======================================================================
void RoadMap::deleteStrandedAgents()
{
    if (_strandedAgents.empty()) return;

    // 登録済みの車両だけを発生順に処理し、重複・削除済みの要求を除外する。
    // Only inspect live vehicles, once each in generation order. A routing
    // failure in the same step may already have removed a queued vehicle.
    const unordered_set<Vehicle*> queued(_strandedAgents.begin(), _strandedAgents.end());
    _strandedAgents.clear();
    vector<VehicleEV*> stranded;
    unordered_set<const ObjectInLane*> retired;
    for (auto* vehicle : AppMates::getObjectManager().vehicles())
    {
        if (!queued.count(vehicle)) continue;
        auto* ev = dynamic_cast<VehicleEV*>(vehicle);
        if (ev && !ev->isWaiting() && !ev->isChargingInCS() && ev->batteryRemain() <= 0)
        {
            stranded.push_back(ev);
            retired.insert(ev);
        }
    }
    if (stranded.empty()) return;

    // 次ステップの予約先は現在車線とは限らない。全車線を一括で処理する。
    // A next-step registration can be on another lane. Scan once per batch.
    for (auto* bundle : _laneBundles)
    {
        for (const auto& lane : bundle->lanes())
        {
            lane.second->removeRetiredAgents(retired);
        }
    }
    for (auto* ev : stranded)
    {
        if (auto* observation = ev->routeObservation())
        {
            observation->batteryDepleted();
        }
        finishStoppedTrip(ev);
    }
}

bool RoadMap::checkLaneConnectivity() const
{
    bool result = true;

    ostringstream ss;
    ss << "check lane connectivity ... ";
    amu::msg::status(cout, ss.str());

    for (auto itr : _intersections)
    {
        result = itr.second->checkLaneConnectivity(true) && result;
    }
    for (auto itr : _sections)
    {
        result = itr.second->checkLaneConnectivity(false) && result;
    }

    ss << "done";
    amu::msg::status(cout, ss.str());
    return result;
}

//======================================================================
void RoadMap::getRegion(
    double& result_xmin, double& result_xmax, double& result_ymin,
    double& result_ymax) const
{
    result_xmin = DBL_MAX;
    result_xmax = -DBL_MAX;
    result_ymin = DBL_MAX;
    result_ymax = -DBL_MAX;

    for (auto itr : _intersections)
    {
        AmuPoint c  = itr.second->center();
        result_xmin = min(result_xmin, c.x());
        result_xmax = max(result_xmax, c.x());
        result_ymin = min(result_ymin, c.y());
        result_ymax = max(result_ymax, c.y());
    }
}

//======================================================================
void RoadMap::printMapSimple(ostream& out) const
{
    amu::msg::title(out, "RoadMap");
    ostringstream ss;
    ss << "Intersections : " << _intersections.size() << endl
       << "(unsignalized : " << _unsignalizedIntersections.size() << ")" << endl
       << "(odNodes      : " << _odNodes.size() << ")" << endl
       << "Sections      : " << _sections.size();
    amu::msg::message(out, ss.str());
}

//======================================================================
void RoadMap::printMapDetail(ostream& out) const
{
    amu::msg::title(out, "Intersection Connection");

    // 表示のためにソートする
    // Sort for display
    map<string, Intersection*> sorted(
        _intersections.begin(), _intersections.end());
    for (auto itr : sorted)
    {
        itr.second->printMapInfo(out);
    }
}

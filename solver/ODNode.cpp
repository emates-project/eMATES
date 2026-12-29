/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file ODNode.cpp
 */
#include "ODNode.hpp"
#include "CSNodeFast.hpp"
#include "AppMates.hpp"
#include "CustomMessage.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LaneBundle.hpp"
#include "LocalLaneRouter.hpp"
#include "ObjectManager.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleEVActor.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleDecision.hpp"
#include "VehicleGlobalRoute.hpp"
#include "VehicleLocation.hpp"
#include "RoadMap.hpp"
#include "io/InflowMonitorWriter.hpp"
#include "io/VehicleTripWriter.hpp"
#include "io/VehicleTypeWriter.hpp"
#ifdef INCLUDE_TRAMS
#include "tram/ODNodeTramExt.hpp"
#include "tram/TramLaneInIntersection.hpp"
#include "tram/TramLaneInSection.hpp"
#include "tram/VehicleTram.hpp"
#endif //INCLUDE_TRAMS
#include <algorithm>
#include <cassert>
#include <deque>
#include <iostream>
#include <list>
#include <string>
#include <typeinfo>
#include <vector>

using namespace std;

namespace
{
// 発地の車間を実際に流入する車両の条件で評価する。
// Test the gap at the origin for the vehicle being admitted.
bool hasSpace(const Lane* lane, const Vehicle* vehicle)
{
#ifdef GENERATE_VEHICLE_VELOCITY_ZERO
    const auto* tail = lane->tailAgent();
    return !tail || tail->distance() - tail->bodyLength() / 2
                        - vehicle->bodyLength() > 1.0;
#else
    const ObjectInLane* tail = nullptr;
    double distance;
    lane->getFrontAgentFar(0.0, 100, &tail, &distance);
    return !tail || distance - tail->bodyLength()
                        > vehicle->determiner()->calcSafetyDistance(
                            lane->speedLimit() / 3.6, 0, 2.0);
#endif
}
} // namespace

//==============================================================================
ODNode::ODNode(const string& id, const string& type, RoadMap* parent)
    : Intersection(id, type, parent)
{
    _lastGenerationTime = 0;
    _lastIncomeTime     = 0;
    _waitsToPushVehicle = false;
    _inflowMonitor      = nullptr;
    _rng.reset();

#ifdef INCLUDE_TRAMS
    _odNodeTramExt = new ODNodeTramExt(this);
#endif //INCLUDE_TRAMS
}

//==============================================================================
ODNode::~ODNode()
{
    for (auto itr : _waitingVehicles)
    {
        delete itr;
    }
    _waitingVehicles.clear();

#ifdef INCLUDE_TRAMS
    delete _odNodeTramExt;
#endif //INCLUDE_TRAMS
}

//==============================================================================
bool ODNode::checkLaneConnectivity(bool isIntersection) const
{
    bool result = true;

    // 単路部から流入したあとの車線
    // Lanes after inflow from section
    for (auto itr : _borders[0]->inPoints())
    {
        for (auto itr_l : lanesFromConnector(itr))
        {
#ifdef INCLUDE_TRAMS
            // 路面電車レーンはここではチェックしない
            // Tram lanes are not checked here
            if (dynamic_cast<TramLaneInIntersection*>(const_cast<Lane*>(itr_l)))
            {
                continue;
            }
#endif //INCLUDE_TRAMS
            if (itr_l->previousLanes().size() == 0)
            {
                ostringstream ss;
                ss << (isIntersection ? "intersection" : "section") << "["
                   << _id << "]: lane[" << itr_l->id()
                   << "] has no upstream lane.";
                amu::msg::warn(ss.str());
                result = false;
            }
        }
    }

    // 単路部へ流出する前の車線
    // Lanes before outflow to section
    for (auto itr : _borders[0]->outPoints())
    {
        for (auto itr_l : lanesToConnector(itr))
        {
#ifdef INCLUDE_TRAMS
            // 路面電車レーンはここではチェックしない
            // Tram lanes are not checked here
            if (dynamic_cast<TramLaneInIntersection*>(const_cast<Lane*>(itr_l)))
            {
                continue;
            }
#endif //INCLUDE_TRAMS
            if (itr_l->nextLanes().size() == 0)
            {
                ostringstream ss;
                ss << (isIntersection ? "intersection" : "section") << "["
                   << _id << "]: lane[" << itr_l->id()
                   << "] has no downstream lane.";
                amu::msg::warn(ss.str());
                result = false;
            }
        }
    }

    return result;
}

//==============================================================================
void ODNode::deleteAgent()
{
    const bool fastStation = dynamic_cast<CSNodeFast*>(this) != nullptr;
    for (auto itr_l : _lanes)
    {
        // [EV] 削除保留エージェントの再登録用
        std::vector<ObjectInLane*> tmpAgents {};
        for (auto itr_a : itr_l.second->agents())
        {
            Vehicle* vehicle = dynamic_cast<Vehicle*>(itr_a);
            if (! vehicle)
            {
                continue;
            }

            // 急速CSでの通過・途中充電はトリップの終点ではない。
            // Neither passage nor an intermediate charging stop ends a trip.
            VehicleEV* ev = dynamic_cast<VehicleEV*>(vehicle);
            if ((fastStation && vehicle->globalRoute()->goal() != this)
                || (ev && (ev->isChargingInCS() || ev->isWaiting())))
            {
                tmpAgents.push_back(itr_a);
                continue;
            }

            if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_TRIP_INFO"))
            {
                // 消去する前にトリップ情報の出力
                // Output trip information before deleting
                VehicleTripWriter writer;
                if (ev)
                {
                    writer.writeVehicleTripEV(ev);
                }
                else
                {
                    writer.writeVehicleTrip(vehicle);
                }
            }
            VehicleTripWriter::writeRouteObservation(vehicle, this);
            AppMates::getObjectManager().deleteVehicle(vehicle);
        }
        itr_l.second->clearAgents();
        // [EV] 削除保留エージェントの再登録
        for(auto* agent : tmpAgents)
        {
            itr_l.second->agents().push_back(agent);
        }
    }
}

//==============================================================================
void ODNode::pushVehicleToRoadMap(RoadMap* roadMap)
{
    assert(!(_waitingVehicles.empty()));

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
#ifdef INCLUDE_TRAMS
    // まず路面電車のみ先に処理する
    // Trams are processed first
    deque<Vehicle*> waitingTrams;
    deque<Vehicle*> tmpWaitingVehicles;
    while (!(_waitingVehicles.empty()))
    {
        if (dynamic_cast<VehicleTram*>(_waitingVehicles.front()))
        {
            waitingTrams.push_back(_waitingVehicles.front());
        }
        else
        {
            tmpWaitingVehicles.push_back(_waitingVehicles.front());
        }
        _waitingVehicles.pop_front();
    }
    _waitingVehicles.swap(tmpWaitingVehicles);

    vector<Vehicle*> skippedTrams;
    while (!waitingTrams.empty())
    {
        _odNodeTramExt->pushTramToRoadMap(roadMap, waitingTrams, skippedTrams);
    }

    if (_waitingVehicles.empty())
    {
        return;
    }
#endif //INCLUDE_TRAMS

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 車両を配置可能なレーンを取得する
    // Get lanes where vehicle can be placed
    deque<const Lane*> possibleLanes;
    _extractOutflowLanesWithEnoughSpace(possibleLanes);
    if (possibleLanes.empty())
    {
        return;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 車両を配置する
    // Place vehicles
    vector<int> order = _rng.getShuffled(possibleLanes.size());
    // 到着順で流出車線数までを調べる。先頭が使えない車線だけを後続に開放する。
    // Bound the search to one request per outgoing lane. A later request
    // may use only a lane unavailable to every earlier request.
    size_t window = min(_waitingVehicles.size(), static_cast<size_t>(numOut(0)));
    while (window && !order.empty())
    {
        auto request = _waitingVehicles.begin();
        if (numOut(0) > 1)
        {
            const auto end = request + window;
            for (; request != end; ++request)
            {
                const auto safe = [&](const Lane* lane) {
#ifdef INCLUDE_TRAMS
                    if (dynamic_cast<const TramLaneInSection*>(lane)) return false;
#endif
                    return LocalLaneRouter::hasDepartureExit(**request, _incSections[0], lane);
                };
                const auto it = find_if(order.rbegin(), order.rend(),
                                        [&](int i) { return safe(possibleLanes[i]); });
                if (it != order.rend())
                {
                    iter_swap(it, order.rbegin());
                    break;
                }
                // 空きがない場合と、横移動が必須の場合を区別する。
                // Retain normal lane changes and recovery if no lane qualifies.
                const auto lanes = _incSections[0]->lanesFrom(this);
                if (none_of(lanes.begin(), lanes.end(), safe)) break;
            }
            if (request == end) break;
        }
        Vehicle* tmpVehicle = *request;
        const Lane* generateLane = possibleLanes[order.back()];
        order.pop_back();
        // 先頭車と車長や安全車間が異なる場合は配置直前に再判定する。
        // Check the selected vehicle's length or safe gap before insertion.
        if (!hasSpace(generateLane, tmpVehicle)) continue;
        _waitingVehicles.erase(request);
        --window;

        if (!_placeVehicleInLane(tmpVehicle, generateLane, roadMap))
        {
            // 車線登録前の失敗．流入・車頭時間の計測対象にしない．
            // No lane owns this vehicle yet. Do not count it as an inflow.
            VehicleTripWriter::writeRouteObservation(tmpVehicle, nullptr);
            AppMates::getObjectManager().deleteVehicle(tmpVehicle);
            break;
        }

        /*
         * 車両属性を出力する
         *   _placeVehicleInLane() から呼び出される ObjectManager::
         *   addVehicleToRoadMap() で識別番号が決まるため，ここで出力する．
         *
         * Output vehicle property
         *   Output it here because the ID number is determined in
         *   ObjectManager::addVehicleToRoadMap() called from
         *   _placeVehicleInLane()
         */
        {
            VehicleTypeWriter writer;
            writer.writeVehicleProperty(tmpVehicle);
        }

        // 流入車両データを記録
        // Record inflow vehicle
        if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_INFLOW_MONITOR")
            && _inflowMonitor)
        {
            ulint headway = AppMates::getTimeManager().time() - _lastIncomeTime;
            ulint genTime = tmpVehicle->location()->generationTime();
            ulint genInterval = genTime - _lastGenerationTime;

            _inflowMonitor->recordInflowVehicle(
                generateLane, tmpVehicle, headway, genTime, genInterval);
        }

        _lastIncomeTime     = AppMates::getTimeManager().time();
        _lastGenerationTime = tmpVehicle->location()->generationTime();
        if (tmpVehicle->routingFailed())
        {
            break; // Local routing failed after insertion.
        }
    }

#ifdef INCLUDE_TRAMS
    // 発生できなかった路面電車を_waitingVehiclesに戻す
    // Put trams that could not be generated to _waitingVehicles
    _waitingVehicles.insert(
        _waitingVehicles.begin(), skippedTrams.begin(), skippedTrams.end());
#endif //INCLUDE_TRAMS
}

//==============================================================================
void ODNode::_extractOutflowLanesWithEnoughSpace(
    std::deque<const Lane*>& result_lanes)
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 他車両の車線変更先となっているレーンを取得する．
     *   発生点付近で車線変更が行われているレーンには車両を配置できない．
     *
     * Get the lanes where other vehicles are changing lanes.
     *   A vehicle cannot be placed in the lanes where other vehicles are
     *   changing lanes near the origin point.
     */
    vector<const Lane*>         shiftTargetLanes;
    const list<const Vehicle*>& notifyVehicles
        = _incSections[0]->watchedVehicles();

    for (auto itr : notifyVehicles)
    {
        // 横移動の開始時に所属車線は移動先に変わり、laneTo は解除される。
        // lanesFrom(this) の各レーンでは始点から車両中心までの距離を使う。
        // At maneuver start the assigned lane becomes the target and laneTo
        // is cleared. On an origin lane measure the center from its start [m].
        const auto* location = itr->location();
        if (itr->decision()->isLaneChangeActive() && location->distance() < 25.0)
        {
            shiftTargetLanes.push_back(location->lane());
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    for (auto itr : _incSections[0]->lanesFrom(this))
    {
        // 車線変更先となっているレーンを除外
        // Exclude lanes that are a target of lane-changing
        if (find(shiftTargetLanes.begin(), shiftTargetLanes.end(), itr)
            != shiftTargetLanes.end())
        {
            continue;
        }

#ifdef INCLUDE_TRAMS
        // 路面電車レーンを除外
        // Exclude tram lane
        if (dynamic_cast<TramLaneInSection*>(const_cast<Lane*>(itr)))
        {
            continue;
        }
#endif //INCLUDE_TRAMS

        if (hasSpace(itr, _waitingVehicles.front())) result_lanes.push_back(itr);
    }
}

//==============================================================================
bool ODNode::_placeVehicleInLane(
    Vehicle* vehicle, const Lane* lane, RoadMap* roadMap)
{
    bool result = AppMates::getObjectManager().addVehicleToRoadMap(vehicle);
    assert(result);

    Section* section = _incSections[0];

    // RoadMap を登録
    // Register RoadMap
    vehicle->setRoadMap(roadMap);

    // 厳格時は配置前に探索する．従来の目的地変更には配置後の位置が必要．
    // Strict routing precedes insertion. Legacy goal replacement needs a position.
    const auto* front = section->anotherIntersection(this);
    if (vehicle->strictRouting())
    {
        if (!vehicle->reroute(this, front))
        {
            return false;
        }
        if (const auto* reason = section->entryRestriction(nullptr, this, *vehicle->body()->type()))
        {
            vehicle->stopRouting(nullptr, this, front, reason);
            return false;
        }
    }

    // 道路上に登場
    // Appear on the road
    vehicle->addToSection(
        roadMap, section, const_cast<Lane*>(lane), vehicle->bodyLength() / 2);

    // グローバル経路を探索する
    // Search global route
    if (!vehicle->strictRouting())
    {
        vehicle->reroute(this, front);
    }
    const_cast<VehicleGlobalRoute*>(vehicle->globalRoute())
        ->setLastPassedIntersectionIndex(this);

    // 発地・流出単路と経路が確定し、最初のローカル経路はまだ選択していない。
    // An actual departure approach is known before the first local lane decision.
    if (AppMates::getGVManager().getFlag("FLAG_PROACTIVE_CHARGING"))
    {
        if (auto* ev = dynamic_cast<VehicleEV*>(vehicle))
        {
            VehicleEVActor::planDeparture(ev, this, front);
        }
    }

    // 経路探索結果にもとづいてローカル経路を探索する
    // Search local route based on the result of global routing
    if (!vehicle->routingFailed())
    {
        vehicle->firstLocalReroute(
            section, const_cast<Lane*>(lane), vehicle->bodyLength() / 2);
    }

    // 流入時刻を保存する
    // Save inflow time
    const_cast<VehicleLocation*>(vehicle->location())
        ->setStartingTime(AppMates::getTimeManager().time());
    return true;
}

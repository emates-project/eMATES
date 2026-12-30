/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file Vehicle.cpp
 */
#include "Vehicle.hpp"
#include "CSNodeFast.hpp"
#include "VehicleEV.hpp"
#include "AppMates.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LaneBundle.hpp"
#include "LaneTraversalTrace.hpp"
#include "ODNode.hpp"
#include "RouterAStarHierarchy.hpp"
#include "RandomNumberGenerator.hpp"
#include "RoadMap.hpp"
#include "RouterBase.hpp"
#include "RouterManager.hpp"
#include "RoutingRecorder.hpp"
#include "Section.hpp"
#include "Signal.hpp"
#include "Simulator.hpp"
#include "SubLaneBundle.hpp"
#include "TimeManager.hpp"
#include "VirtualLeader.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <sstream>
#include <stdexcept>
#include <AmuConverter.hpp>
#include <AmuPoint.hpp>
#include <AmuVector.hpp>
#ifdef INCLUDE_PEDESTRIANS
#include "ped/VehiclePedExt.hpp"
#endif //INCLUDE_PEDESTRIANS

using namespace std;
using amu::converter::toUnderlying;
using namespace amu::geometry;
using namespace amu::math;

//==============================================================================
Vehicle::Vehicle() : _id()
{
    _rng.reset();
    _scene.initDriver(_rng.seed());
    _routingParams[toUnderlying(RoutingParamIndex::CS_WAIT_TIME)] = DEFAULT_CS_WAIT_TIME_WEIGHT;

    _body->setVehicle(this);
    _behavior.setVehicle(this);
    _decision.setVehicle(this);
    _localRoute.setVehicle(this);
    _location.setVehicle(this);
    _scene.setVehicle(this);

    _perceiver.setVehicle(
        this, &_behavior, _body.get(), &_decision, &_globalRoute, &_localRoute,
        &_location, &_scene);
    _lcPerceiver.setVehicle(
        this, &_behavior, _body.get(), &_decision, &_localRoute, &_location, &_scene,
        &_localRouter);
    _determiner.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _lcDeterminer.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _actor->setVehicle(
        this, &_behavior, _body.get(), &_decision, &_globalRoute, &_localRoute,
        &_location, &_scene, &_localRouter, &_blinker);
    _lcActor.setVehicle(
        this, _body.get(), &_behavior, &_decision, &_location, &_scene);
    _localRouter.setVehicle(this, &_globalRoute, &_localRoute);

    _localRoute.clearLocalRoute();
    _preferredNetworkRank = INT_MAX;
    _blinker.setNone();

#ifdef INCLUDE_PEDESTRIANS
    _pedExt = new VehiclePedExt();
    _pedExt->setVehicle(
        this, &_behavior, _body.get(), &_globalRoute, &_location, &_scene);
    _perceiver.setPedExt(_pedExt);
#endif //INCLUDE_PEDESTRIANS
}

//==============================================================================
Vehicle::~Vehicle()
{
    if (_location.intersection())
    {
        const_cast<Intersection*>(_location.intersection())
            ->eraseWatchedVehicle(this);
    }
    if (_location.section())
    {
        const_cast<Section*>(_location.section())->eraseWatchedVehicle(this);
    }

#ifdef INCLUDE_PEDESTRIANS
    delete _pedExt;
#endif //INCLUDE_PEDESTRIANS
}

//==============================================================================
void Vehicle::setRoutingParams(const vector<double>& params)
{
    if (params.size() != VEHICLE_ROUTING_PARAMETER_SIZE
        && params.size() != VEHICLE_ROUTING_PROFILE_SIZE)
    {
        throw invalid_argument("Expected seven or eight routing weights");
    }
    // 7列で再設定したときに前の8列目を残さない。
    // Reset a previous override when assigning a seven-column profile.
    const auto waitIndex = toUnderlying(RoutingParamIndex::CS_WAIT_TIME);
    const double waitWeight = params.size() == VEHICLE_ROUTING_PROFILE_SIZE
        ? params[waitIndex] : DEFAULT_CS_WAIT_TIME_WEIGHT;
    if (!isfinite(waitWeight) || waitWeight < 0)
    {
        throw invalid_argument("CS_WAIT_TIME must be finite and nonnegative");
    }
    copy_n(params.begin(), VEHICLE_ROUTING_PARAMETER_SIZE, _routingParams);
    _routingParams[waitIndex] = waitWeight;
}

//==============================================================================
void Vehicle::preperceive()
{
    _lcPerceiver.preperceive();
    if (_laneTrace && _location.section() && _decision.isLaneChangeRequired()
        && !_decision.isLaneChangeActive() && _localRoute.requiresLaneChange())
    {
        const auto* from = _location.prevIntersection();
        const auto* via = _location.section()->anotherIntersection(from);
        const auto* intended = _globalRoute.next(from, via);
        const auto* ev = dynamic_cast<const VehicleEV*>(this);
        _laneTrace->request(AppMates::getTimeManager().time(), _location.lane()->id(),
            _localRoute.targetLane()->id(), intended ? intended->id() : "-",
            ev && ev->targetCS() ? ev->targetCS()->id() : "-",
            _localRouter.reducesRequiredShifts(_localRoute.targetDirection()));
    }
    _perceiver.preperceive();
}

//==============================================================================
void Vehicle::perceive()
{
    // スリープ中は何もしない
    // Do nothing during inactive
    if (_behavior.sleepDuration() > 0)
    {
        return;
    }
    _lcPerceiver.perceive();
    _perceiver.perceive();
}

//==============================================================================
void Vehicle::determine()
{
    if (_location.section())
    {
        _lcDeterminer.determine();
        if (_laneTrace && !_decision.isLaneChangeActive() && !_decision.isLaneChangeExecutable()
            && _localRoute.requiresLaneChange() && _behavior.sleepDuration() <= 0)
            _laneTrace->change(_decision.isLaneChangeRequired() ? "gap" : "unavailable");
    }
    _determiner.determine();
}

//==============================================================================
void Vehicle::act()
{
    if (_location.section())
    {
        _lcActor.act();
    }
    _actor->act();
}

//==============================================================================
void Vehicle::postact()
{
    _actor->postact();
}

//==============================================================================
void Vehicle::setInitialGates(vector<const Intersection*>& gates)
{
    _globalRoute.setGates(gates);
    if (AppMates::getGVManager().getFlag("FLAG_TRACE_LANE_LOOKAHEAD"))
        _laneTrace.reset(new LaneTraversalTrace);
    _strictRouting = AppMates::getGVManager().getFlag("FLAG_STRICT_ROUTING");
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_ROUTE_OBSERVATIONS"))
    {
        // Preserve the request before rerouting or inserting a charging stop.
        _routeObservation.reset(new RouteObservation(gates));
    }
}

//==============================================================================
void Vehicle::traceSectionEntry()
{
    const auto* from = _location.prevIntersection();
    const auto* via = _location.section()->anotherIntersection(from);
    const auto* ev = dynamic_cast<const VehicleEV*>(this);
    _laneTrace->enter(AppMates::getTimeManager().time(), from->id(), via->id(),
        _location.lane()->id(), ev && ev->targetCS() ? ev->targetCS()->id() : "-",
        max(0, _globalRoute.lastPassedGateIndex()), ev ? ev->chargingVisits().size() : 0);
}

//==============================================================================
bool Vehicle::addToSection(
    RoadMap* roadMap, Section* section, const Lane* lane, double distance)
{
    // 車両が初めて登場したときにだけ呼ばれる
    // Called only when the car first appears
    assert(_location.roadMap());

    _location.setRoadMap(roadMap);
    _location.setSection(section);
    _location.setPrevIntersection(
        section->intersection(!(section->isUp(lane))));
    _location.setDistance(distance);
    _location.beginSection(AppMates::getTimeManager().time(), distance);

    _location.setLane(lane);
    if (_laneTrace) traceSectionEntry();

    if (_routeObservation)
    {
        _routeObservation->enteredSection(
            nullptr, _location.prevIntersection(), section, *_body->type());
    }

#ifdef GENERATE_VEHICLE_VELOCITY_ZERO
    _behavior.setVelocity(0);
#else  //GENERATE_VEHICLE_VELOCITY_ZERO not defined
    _behavior.setVelocity(lane->speedLimit() / 3600); //[km/h]->[m/ms]
#endif //GENERATE_VEHICLE_VELOCITY_ZERO

    double limit
        = AppMates::getGVManager().getNumeric("GENERATE_VELOCITY_LIMIT")
        / 3600.0;
    if (limit >= 0.0 && _behavior.velocity() > limit)
    {
        _behavior.setVelocity(limit);
    }

    const_cast<Lane*>(lane)->putAgent(this);
    return true;
}

//==============================================================================
void Vehicle::firstLocalReroute(
    const Section* section, const Lane* lane, double distance)
{
    _localRouter.clear();
    _localRouter.localReroute(section, lane, distance);
    if (_routingFailed)
    {
        return;
    }
    _location.setNextLane(_localRouter.nextLaneWithoutLaneChange(lane));
    _location.setPrevLane(lane);
}

//==============================================================================
bool Vehicle::endsRoadLegAt(const LaneBundle* bundle) const
{
    const auto* node = dynamic_cast<const ODNode*>(bundle);
    if (!node)
    {
        return false;
    }
    // 通過する急速CSでは通常の交差点と同じ車線・規制を使う。
    // Use normal intersection lanes and restrictions at through stations.
    if (!dynamic_cast<const CSNodeFast*>(node) || node == _globalRoute.goal())
    {
        return true;
    }
    const auto* ev = dynamic_cast<const VehicleEV*>(this);
    return ev && ev->targetCS() == node;
}

//==============================================================================
bool Vehicle::isAwayFromOriginNode() const
{
    if (_location.tripLength() < AppMates::getGVManager().getNumeric(
            "NO_OUTPUT_LENGTH_FROM_ORIGIN_NODE"))
    {
        return false;
    }
    return true;
}

//==============================================================================
int Vehicle::directionFrom() const
{
    const Intersection* inter;
    if (_location.intersection())
    {
        inter = _location.intersection();
    }
    else
    {
        inter = _location.section()->intersection(
            _location.section()->isUp(_location.lane()));
    }
    if (inter)
    {
        auto liInter = _localRoute.lanesInIntersection();
        assert(inter->containsLane(*liInter.begin()));
        return inter->direction((*liInter.begin())->beginConnector());
    }
    else
    {
        return -1;
    }
}

//==============================================================================
int Vehicle::directionTo() const
{
    const Intersection* inter;
    if (_location.intersection())
    {
        inter = _location.intersection();
    }
    else
    {
        inter = _location.section()->intersection(
            _location.section()->isUp(_location.lane()));
    }
    if (inter)
    {
        auto liInter = _localRoute.lanesInIntersection();
        assert(inter->containsLane(*liInter.rbegin()));
        return inter->direction((*liInter.rbegin())->endConnector());
    }
    else
    {
        return -1;
    }
}

//==============================================================================
bool Vehicle::isUnintendedTerminal(const Intersection* next) const
{
    if (!next || next == _globalRoute.goal() || !endsRoadLegAt(next))
    {
        return false;
    }
    const auto* ev = dynamic_cast<const VehicleEV*>(this);
    return !ev || ev->targetCS() != next;
}

//==============================================================================
bool Vehicle::reroute(const Intersection* rear, const Intersection* front,
                      bool allowGoalChange)
{
    /*
     * 経路探索に失敗した場合の繰り返し回数
     *   探索に失敗すると目的地を変更して再探索を試みる
     *
     * Number of rerouting when routing fails
     *   After a routing failed, change the destination and try again.
     */
    const int maxRerouting = 2;

    for (int i = 0; i < maxRerouting; i++)
    {
        // 走行中の再探索である場合はカウンタをインクリメント
        // If rerouting while driving, increment the counter
        if (rear != _globalRoute.start())
        {
            _globalRoute.incrementNumRerouting();
        }

        // 経路選択器を取得
        // Get router
        RouterBase* router = AppMates::getRouterManager().assignRouter();

        // 属性を設定
        // Set attributes
        router->setId(_id);
        router->setVehicleType(_body->type());
        router->setWeights(_routingParams);
        if (dynamic_cast<RouterAStarHierarchy*>(router))
        {
            dynamic_cast<RouterAStarHierarchy*>(router)
                ->setPreferredNetworkRank(_preferredNetworkRank);
        }
        router->setRandomNumberGenerator(&_rng);

        // 経由すべき交差点
        // Intersections to be passed
        vector<const Intersection*> gates;
        const auto* ev = dynamic_cast<const VehicleEV*>(this);
        const auto* stop = i == 0 && ev ? ev->targetCS() : nullptr;
        if (stop)
        {
            // 再探索に充電先を合成する。代替目的地には引き継がない。
            // Apply the stop to this reroute, never to a fallback destination.
            gates = _globalRoute.gatesForChargingStop(front, stop);
        }
        else
        {
            _globalRoute.getGatesToPass(gates);
        }

        if (stop && stop != _globalRoute.goal())
        {
            // 充電後の出発は通常の通過と同一キャッシュキーを使えない。
            // A service departure cannot share the ordinary through-route key.
            vector<double> costs;
            const double travelled = _location.section() == rear->nextSection(front)
                ? _location.distanceFromInflowBorder() : 0;
            _globalRoute.setRoute(router->searchTrial(rear, front, gates, costs, travelled, stop));
        }
        else
        {
            _globalRoute.setRoute(router->search(rear, front, gates));
        }

        // 経路選択器を返却
        // Return path router
        AppMates::getRouterManager().releaseRouter(router);

        if (_laneTrace && rear && front)
            _laneTrace->search(AppMates::getTimeManager().time(), rear->id(), front->id(),
                               _globalRoute.route().isValid());

        if (_globalRoute.route().isValid())
        {
            if (!allowGoalChange)
            {
                // 現在の単路から復帰する。通過済みの経由地を再消費しない。
                // Rebase at this section without consuming another waypoint.
                _globalRoute.resetLastPassedIntersectionIndex();
            }
            break;
        }

        // 経路選択に失敗した場合は新しい目的地を設定
        // Set new destination if routing fails
        if (_routeObservation)
        {
            _routeObservation->failedSearch(rear, _globalRoute.goal());
        }
        if (_strictRouting)
        {
            stopRouting(rear, nullptr, _globalRoute.goal(), "no_route");
            return false;
        }
        if (!allowGoalChange)
        {
            return false;
        }
        _setNewGoal();
    }
    return _globalRoute.route().isValid();
}

//==============================================================================
void Vehicle::failMandatoryTurn(
    const Intersection* from, const Intersection* via, const Intersection* to)
{
    if (_routingFailed) return;
    const char* reason = "mandatory_turn_unreachable";
    if (_strictRouting)
    {
        stopRouting(from, via, to, reason);
        return;
    }
    if (_behavior.isNotifying()) _actor->unnotify();
    _recordRoutingFailure(from, via, to, reason);
    const_cast<RoadMap*>(_location.roadMap())->queueFailedTurn(this);
#pragma omp critical(out_critical)
    {
        cerr << "WARNING: vehicle=" << _id << " reason=" << reason
             << " via=" << via->id() << " to=" << to->id()
             << " goal=" << _globalRoute.goal()->id() << endl;
    }
}

//==============================================================================
void Vehicle::stopRouting(
    const Intersection* from, const Intersection* via,
    const Intersection* to, const char* reason)
{
    // 通常モードでも通過禁止や電力量不足以外の計画異常は計算を停止する。
    // A passage ban or non-energy planning failure can also stop a normal run.
    assert(_strictRouting || (dynamic_cast<const VehicleEV*>(this)
                              && static_cast<const VehicleEV*>(this)->isRunningToCharge())
                          || (via && dynamic_cast<const CSNodeFast*>(via)
                              && !static_cast<const CSNodeFast*>(via)->allowsPassage()));
    if (_routingFailed)
    {
        return;
    }
    _recordRoutingFailure(from, via, to, reason);
    AppMates::getRouterManager().reportRoutingFailure();
#pragma omp critical(out_critical)
    {
        cerr << "ERROR: " << (_strictRouting ? "strict " : "") << "routing stopped: vehicle=" << _id
             << " type=" << *_body->type() << " goal=" << _globalRoute.goal()->id()
             << " reason=" << reason << " from=" << (from ? from->id() : "-")
             << " via=" << (via ? via->id() : "-") << " to=" << (to ? to->id() : "-")
             << endl;
    }
}

//==============================================================================
void Vehicle::_recordRoutingFailure(
    const Intersection* from, const Intersection* via,
    const Intersection* to, const char* reason)
{
    assert(!_routingFailed);
    _routingFailed = true;
    if (_routeObservation)
    {
        _routeObservation->events.push_back({
            AppMates::getTimeManager().time(), "routing_stopped", from, via, to, reason});
    }
}

//==============================================================================
void Vehicle::_setNewGoal()
{
    // 現在の目的地への経路探索は失敗したのでfailedGoalsに登録
    // Register to failedGoals since routing to current goal has failed.
    _globalRoute.addFailedGoal(_globalRoute.goal());

    auto odNodes = _location.roadMap()->odNodes();

    double              minAngle = 10000;
    const Intersection* newGoal  = NULL;

    for (auto itr : odNodes)
    {
        const Intersection* inter = itr;
        if (find(
                _globalRoute.failedGoals().begin(),
                _globalRoute.failedGoals().end(), inter)
            != _globalRoute.failedGoals().end())
        {
            continue;
        }

        AmuVector dv(_location.position(), inter->center());
        double    angle = _location.directionVector().calcAngle(dv);
        if (fabs(angle) < minAngle)
        {
            minAngle = fabs(angle);
            newGoal  = itr;
        }
    }

    // 候補がなければ最初の目的地に戻す
    // Reset to the first goal if there are no candidates
    if (!newGoal)
    {
        newGoal = _globalRoute.failedGoal(0);
    }

    if (newGoal != _globalRoute.goal())
    {
        // 初回の失敗先が元の目的地。観測出力の有無によらず保持される。
        // The first failed goal preserves the request even without observations.
        AppMates::getRouterManager().reportGoalChange(
            _id, _globalRoute.start()->id(), _globalRoute.failedGoal(0)->id(),
            _globalRoute.goal()->id(), newGoal->id());
    }
    if (_routeObservation)
    {
        _routeObservation->changedGoal(_globalRoute.goal(), newGoal);
    }

    vector<const Intersection*> gates;
    gates.clear();
    gates.push_back(_globalRoute.start());
    gates.push_back(newGoal);
    _globalRoute.setGates(gates);
    // 代替目的地が出発地と同じ場合は、従来どおり通過済みとして扱う。
    // Preserve legacy progress when the fallback goal is the origin itself.
    _globalRoute.setLastPassedGateIndex(_globalRoute.start());
}

//==============================================================================
void Vehicle::print(ostream& out) const
{
    stringstream ss;

    ss << "--- Vehicle Information ---" << endl;
    ss << "ID: " << _id << ", Type: " << *(_body->type()) << endl;

    _location.print(ss);
    _behavior.print(ss);

    ss << "Routing Parameter: (" << _routingParams[0];
    for (unsigned int i = 1; i < VEHICLE_ROUTING_PROFILE_SIZE; ++i)
    {
        ss << ", " << _routingParams[i];
    }
    ss << ")" << endl;

    ss << "PreferredNetworkRank: " << _preferredNetworkRank << endl;

    _globalRoute.print(ss);
    _localRoute.print(ss);

    _localRouter.print(ss);
    _decision.printLaneChangeFlags(ss);

    _scene.print(ss);
    ss << endl;

#pragma omp critical(out_critical)
    out << ss.str();
}

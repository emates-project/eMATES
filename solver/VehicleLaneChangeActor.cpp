/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleLaneChangeActor.cpp
 */
#include "VehicleLaneChangeActor.hpp"
#include "AppMates.hpp"
#include "GVManager.hpp"
#include "Lane.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleActor.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <sstream>

using namespace std;
using namespace amu::geometry;
using LP = LanePosition;

//======================================================================
void VehicleLaneChangeActor::setVehicle(
    Vehicle* vehicle, VehicleBodyProperty* body, VehicleBehavior* behavior,
    VehicleDecision* decision, VehicleLocation* location, VehicleScene* scene)
{
    _vehicle  = vehicle;
    _body     = body;
    _behavior = behavior;
    _decision = decision;
    _location = location;
    _scene    = scene;
}

//======================================================================
void VehicleLaneChangeActor::act()
{
    if (_decision->isLaneChangeExecutable()
        && !(_decision->isLaneChangeActive()))
    {
        // 車線変更を開始
        // Start lane-change
        _startLaneChange();
    }
    if (_decision->isLaneChangeActive())
    {
        // 車線変更中
        // During changing lanes
        _updateError();
    }
}

//======================================================================
void VehicleLaneChangeActor::_startLaneChange()
{
    const Lane* nextLane = _behavior->laneTo();
    if (!nextLane || !(_behavior->distanceTo() >= 0
                       && _behavior->distanceTo() < nextLane->length()))
    {
        _decision->setIsLaneChangeExecutable(false);
        return;
    }

    if (AppMates::getGVManager().getFlag("FLAG_DYNAMIC_LANE_LOOKAHEAD"))
    {
        // 車間が開くまでに進んだ分を反映し、実行開始時の両車線を検査する。
        // Recheck both lanes at acceptance, after any time spent waiting for a gap.
        const auto* section = _location->section();
        const double dt = AppMates::getTimeManager().unit(); // ms
        const double lateral = AppMates::getGVManager().getNumeric("ERROR_VELOCITY") / 3600.;
        const double width = section->laneWidth();
        const double room = min(section->distanceToNext(_location->lane(), _location->distance()),
                                section->distanceToNext(nextLane, _behavior->distanceTo()));
        // 横方向を先に更新する。完了ステップより前の縦移動だけを数える。
        // Lateral motion precedes forward motion. Count only forward steps before
        // completion. The first acceleration is known, later ones are bounded.
        const double steps = lateral > 0 && dt > 0 ? ceil(width / (lateral * dt)) - 1 : -1;
        const double first = max(0., _behavior->velocity() + _decision->decidedAccel() * dt);
        const double travel = dt * steps
            * (first + 0.5 * (steps - 1) * dt * _body->maxAcceleration());
        if (!(steps >= 0 && isfinite(travel) && room > travel))
        {
            _decision->setIsLaneChangeExecutable(false);
            _traceLaneChange("defer");
            return;
        }
        // 初回のゼロ値や前回の符号を引き継がない。
        // Use this maneuver's signed speed from the first lateral step.
        _behavior->setErrorVelocity(
            _vehicle->localRoute()->targetDirection() == LP::Left ? lateral : -lateral);
    }
    _decision->setIsLaneChangeActive(true);
    if (_vehicle->localRoute()->targetDirection() == LP::Left)
    {
        _errorRemaining = -(_vehicle->location()->section()->laneWidth());
    }
    else
    {
        _errorRemaining = _vehicle->location()->section()->laneWidth();
    }

    _location->setLane(nextLane);
    _location->setDistance(_behavior->distanceTo());
    _traceLaneChange("start");

    // 新しい所属車線から postact で交差点内の進路と転回方向を更新する。
    // Rebuild the connector and turn from the actual lane in postact.
    _location->setNextLane(nullptr);
    const_cast<VehicleActor*>(_vehicle->actor())->setRequiresLocalReroute(true);

    // 車線変更に使用した変数のクリア
    // Clear variables used for lane-change
    _scene->setDesiredLaneTo(nullptr);
    _scene->setDesiredDistanceTo(0);
    _behavior->setLaneTo(nullptr);
    _behavior->setDistanceTo(0);
    _decision->setIsLaneChangeRequired(false);
    _decision->setIsLaneChangeExecutable(false);
    // VehicleDecision::_isLaneChangeActive は _finishLaneChange() でクリア
    // Clear VehicleDecision::_isLaneChangeActive in _finishLaneChange() .

    _scene->setAdjLeader(nullptr);
    _scene->setAdjLeaderDiff(0);
    _scene->setAdjFollower(nullptr);
    _scene->setAdjFollowerDiff(0);
}

//======================================================================
void VehicleLaneChangeActor::_updateError()
{
    _errorRemaining
        += _behavior->errorVelocity() * AppMates::getTimeManager().unit();

    // 横移動がちょうど整数ステップのときの丸め残り [m]。
    // Ignore sub-nanometre roundoff for an integral number of lateral steps.
    if (abs(_errorRemaining) < 1.e-9
        && AppMates::getGVManager().getFlag("FLAG_DYNAMIC_LANE_LOOKAHEAD"))
    {
        _errorRemaining = 0;
    }

    if ((_vehicle->localRoute()->targetDirection() == LP::Right
         && _errorRemaining <= 0)
        || (_vehicle->localRoute()->targetDirection() == LP::Left
            && _errorRemaining >= 0))
    {
        _finishLaneChange();
    }
    else
    {
        _location->setError(_errorRemaining);
    }
}

//======================================================================
void VehicleLaneChangeActor::_finishLaneChange(bool aborted)
{
    _traceLaneChange(aborted ? "abort" : "finish");
    _errorRemaining = 0;
    _location->setError(0);

    // フラグのクリア
    // Clear variable
    _decision->setIsLaneChangeActive(false);

    VehicleActor* actor = const_cast<VehicleActor*>(_vehicle->actor());
    actor->unnotify();
    actor->setRequiresLocalReroute(true);
}

//======================================================================
void VehicleLaneChangeActor::abortLaneChange()
{
    _finishLaneChange(true);
}

//======================================================================
void VehicleLaneChangeActor::_traceLaneChange(const char* event) const
{
    if (!AppMates::getGVManager().getFlag("FLAG_TRACE_LANE_LOOKAHEAD"))
    {
        return;
    }
    ostringstream out;
    out << "lane_shift event=" << event << " vehicle=" << _vehicle->id()
        << " section=" << _location->section()->id()
        << " lane=" << _location->lane()->id()
        << " distance_m=" << _location->distance()
        << " time_ms=" << AppMates::getTimeManager().time() << '\n';
#pragma omp critical(out_critical)
    cout << out.str();
}

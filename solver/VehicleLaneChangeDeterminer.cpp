/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleLaneChangeDeterminer.cpp
 */
#include "VehicleLaneChangeDeterminer.hpp"
#include "AppMates.hpp"
#include "GVManager.hpp"
#include "LoggerManager.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleScene.hpp"
#include "io/Logger.hpp"
#include <cassert>

using namespace std;
using LP = LanePosition;

//======================================================================
void VehicleLaneChangeDeterminer::setVehicle(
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
void VehicleLaneChangeDeterminer::determine()
{
    // 未観測の車間を空きとみなさない。進行中の横移動は継続する。
    // A skipped perception tick cannot authorize a new shift.
    if (!_decision->isLaneChangeActive() && !_scene->desiredLaneTo())
    {
        _decision->setIsLaneChangeExecutable(false);
        _behavior->setLaneTo(nullptr);
        _behavior->setDistanceTo(0);
        return;
    }
    if (_decision->isLaneChangeRequired() || _decision->isLaneChangeExecutable()
        || _decision->isLaneChangeActive())
    {
        _behavior->setLaneTo(_scene->desiredLaneTo());
        _behavior->setDistanceTo(_scene->desiredDistanceTo());
    }

    // 車線変更中
    // During changing lanes
    if (_decision->isLaneChangeActive())
    {
        _renewErrorVelocity();
        return;
    }

    // 車線変更が必要であるが実行可能でない場合
    // When a lane-change is required but not executable
    else if (
        _decision->isLaneChangeRequired()
        && !(_decision->isLaneChangeExecutable())
        && !(_decision->isLaneChangeActive()))
    {
        _judgeGapAcceptance();
    }
}

//======================================================================
void VehicleLaneChangeDeterminer::_judgeGapAcceptance()
{
    // 車線変更が実行可能と判定されたのちは何もしない
    // Do nothing after lane-change is judged to be executable
    if (!(_decision->isLaneChangeRequired())
        || _decision->isLaneChangeExecutable()
        || _decision->isLaneChangeActive())
    {
        return;
    }

    // 車線変更は単路部内のみ可能
    // Lane-change is allowed only on section
    assert(_location->section());

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 先行車と自車による判定
    // Judgment by the preceding car and the subject car
    if (_scene->adjLeader()
        && !isGapAcceptable(
            _scene->adjLeaderDiff(), _scene->adjLeader(), _vehicle))
    {
        return;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 後続車と自車による判定
    // Judgment by the subject car and the following car
    if (_scene->adjFollower()
        && !(isGapAcceptable(
                 _scene->adjFollowerDiff(), _vehicle, _scene->adjFollower())))
    {
        return;
    }

    _decision->setIsLaneChangeExecutable(true);
}

//======================================================================
bool VehicleLaneChangeDeterminer::isGapAcceptable(
    double gap, const Vehicle* leader, const Vehicle* follower) const
{
    ASSERT_MSG((leader != _vehicle) || (follower != _vehicle));
    // Reject contact before the stopped-follower courtesy exception.
    if (!(gap > 1e-12))
    {
        return false;
    }

    // 相対速度で希望車間が小さくなっても、車線変更先で追従する車の
    // 1刻みの移動制限は残る。行動前の車間で最大制動時の前進量を確保する。
    // A receding leader can reduce the desired gap to almost zero. The
    // movement cap still uses the observed gap, even under maximum braking.
    const double dt = AppMates::getTimeManager().unit(); // ms
    if ((follower->velocity() + follower->body()->maxDeceleration() * dt) * dt > gap)
    {
        return false;
    }

    // 安全距離を算出
    // Calculate safety distance
    /**
     * @todo 他者のdeterminerやsceneを見えてよいか検討が必要
     */
    double relVelocity = follower->velocity() - leader->velocity();
    double sDis        = follower->determiner()->calcSafetyDistance(
        follower->velocity(), relVelocity, follower->scene()->desiredHeadway());
    if (sDis < 0)
    {
        return false;
    }

    // 後続車が停車して譲ってくれている状況
    // Situation where the following car stops and give way
    else if (follower != _vehicle && follower->velocity() < 1.0e-6)
    {
        return true;
    }

    // 後車の制動限界と変更要求車の効用で許容値を決める。等号は受容。
    // The follower supplies the braking limit, the requester the utility.
    // Equality is acceptable. Both accelerations are in m/ms².
    const double accel
        = follower->determiner()->predictLaneChangeAcceleration(gap, sDis);
    const double threshold = follower->body()->maxDeceleration()
        * _vehicle->localRoute()->targetUtility();
    if (accel < threshold)
    {
        return false;
    }

    return true;
}

//======================================================================
void VehicleLaneChangeDeterminer::_renewErrorVelocity()
{
    if (_decision->isLaneChangeActive())
    {
        if (_vehicle->localRoute()->targetDirection() == LP::Left)
        {
            _behavior->setErrorVelocity(
                AppMates::getGVManager().getNumeric("ERROR_VELOCITY") / 3600.0);
        }
        else
        {
            _behavior->setErrorVelocity(
                -AppMates::getGVManager().getNumeric("ERROR_VELOCITY")
                / 3600.0);
        }
    }
}

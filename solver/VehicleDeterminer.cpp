/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleDeterminer.cpp
 */
#include "VehicleDeterminer.hpp"
#include "AppMates.hpp"
#include "LaneShiftWindow.hpp"
#include "TimeManager.hpp"
#include "LoggerManager.hpp"
#include "Vehicle.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#include "VirtualLeader.hpp"
#include "io/Logger.hpp"
#include <vector>
#include <algorithm>
#include <cmath>
#include <cassert>
#include <sstream>

using namespace std;

//======================================================================
void VehicleDeterminer::setVehicle(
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
void VehicleDeterminer::determine()
{
    _determineAcceleration();
}

//======================================================================
void VehicleDeterminer::_determineAcceleration()
{
    if (_behavior->sleepDuration() > 0)
    {
        return;
    }

    // 加速度候補
    // Acceleration candidates
    vector<double> accelCandidates;

    // 自由走行（前方の状況を考慮しない）
    // Flee flow (Not consider conditions ahead)
    double aMax = _body->maxAcceleration()
        * (1 - (_vehicle->velocity() / _scene->vMax()));
    // 発進だけを遅らせ、制動候補と物理上限は維持する。
    // Hold positive acceleration only. Keep braking and physical limits.
    accelCandidates.push_back(_scene->holdsStart() ? min(0., aMax) : aMax);

    // 前方の状況に応じた最適な加速度の算出
    // Calculate optimal acceleration according to conditions ahead
    const vector<const VirtualLeader*>& leaders = _scene->leaders();
    for (auto itr : leaders)
    {
        // 実車間の符号を保持する。仮想制約の符号は従来の二乗と等価に扱う。
        // Preserve the sign of bumper gaps. Other constraints used a
        // squared offset, including virtual stop points already passed.
        const bool following = itr->vlType() == VirtualLeader::VEHICLE_FRONT
            || itr->vlType() == VirtualLeader::LC_ADJ_LEADER;
        const double gap = following ? itr->distance() : abs(itr->distance());
        if (following && gap <= 0)
        {
            ++_nonpositiveGaps;
        }
        const double closing = _vehicle->velocity() - itr->velocity();
        double headway = _scene->desiredHeadway();
        // 変更準備で短縮した時隔を、実前車に接近する間だけ戻す。
        // 最大制動で速度差を解消する時間 [ms] を加え、個人の通常値を上限とする。
        // Only when closing on the actual leader, restore up to the normal
        // headway by the time [ms] needed to shed the speed difference.
        // Keep lane-change acceptance and relaxation on the original target.
        if (itr->vlType() == VirtualLeader::VEHICLE_FRONT && closing > 0
            && headway < _scene->normalHeadway() && _body->maxDeceleration() < 0)
        {
            headway = min(_scene->normalHeadway(),
                          headway + closing / (-_body->maxDeceleration()));
        }
        accelCandidates.push_back(calcAcceleration(gap, closing, headway));
    }

    // 最も遅い候補を選ぶ
    // Pick the lowest candidate
    assert(!accelCandidates.empty());
    const auto minimum = min_element(accelCandidates.begin(), accelCandidates.end());
    double accel = *minimum;
    if (auto* m = _scene->motion())
    {
        if (minimum == accelCandidates.begin())
            m->decision = _scene->holdsStart() ? "start_hold" : "free";
        else
            m->leader = leaders[minimum - accelCandidates.begin() - 1];
    }

    // 必須変更を残す入口まで、選択済みの交差点内レーンも距離に含める。
    // Brake toward a mandatory shift, including the selected connector lengths.
    // Preserve stronger car-following / signal braking and physical limits.
    const double target = _vehicle->localRouter()->entrySpeed();
    if (target > 0 && _body->maxDeceleration() < 0)
    {
        const auto& path = _vehicle->localRoute()->localRoute();
        const auto here = find(path.begin(), path.end(), _location->lane());
        if (here != path.end() && here + 1 != path.end())
        {
            double distance = -_location->distance();
            for (auto it = here; it + 1 != path.end(); ++it) distance += (*it)->length();
            const double dt = AppMates::getTimeManager().unit();
            const double limit = LaneShiftWindow::approachSpeed(
                target, max(0., distance), -_body->maxDeceleration(), dt);
            const double targetAccel = (limit - _behavior->velocity()) / dt;
            if (targetAccel < accel && _scene->motion())
            {
                _scene->motion()->leader = nullptr;
                _scene->motion()->decision = "entry_speed";
            }
            accel = min(accel, targetAccel);
        }
    }

    /*
     * 最大加速度，最大減速度を越えた場合の処理
     *
     * Processing when maximum acceleration and maximum deceleration
     * are exceeded
     */
    if (accel > _body->maxAcceleration())
    {
        accel = _body->maxAcceleration();
    }
    else if (accel < _body->maxDeceleration())
    {
        accel = _body->maxDeceleration();
    }

    _decision->setDecidedAccel(accel);

    return;
}

//======================================================================
double VehicleDeterminer::calcAcceleration(
    double distance, double relVelocity, double desiredHeadway) const
{
    // 接触・重なりでは除算前に制動する。単位は m。
    // Brake before division at contact, including sub-picometre gaps [m].
    if (!(distance > 1e-12))
    {
        return _body->maxDeceleration();
    }
    double sDis
        = calcSafetyDistance(_vehicle->velocity(), relVelocity, desiredHeadway);
    const double candidate = _body->maxAcceleration()
        * min((1 - pow(_vehicle->velocity() / _scene->vMax(), 4.0)),
              (1 - pow(sDis / distance, 2.0)));
    return max(_body->maxDeceleration(), candidate);
}

//======================================================================
double VehicleDeterminer::calcAcceleration(
    double distance, double safetyDistance) const
{
    return predictLaneChangeAcceleration(distance, safetyDistance);
}

//======================================================================
double VehicleDeterminer::predictLaneChangeAcceleration(
    double distance, double safetyDistance) const
{
    if (!(distance > 1e-12))
    {
        return _body->maxDeceleration();
    }
    // 速度と車間の負荷を加算する。最大減速度で丸めると、効用が1のときに
    // 物理限界を超える減速要求も閾値と等しくなり、受容されてしまう。
    // Sum both penalties. Clipping would let a demand beyond the braking
    // limit pass as equality when the lane change utility is one.
    return _body->maxAcceleration()
        * (1 - pow(_vehicle->velocity() / _scene->vMax(), 4.0)
           - pow(safetyDistance / distance, 2.0));
}

//======================================================================
double VehicleDeterminer::calcSafetyDistance(
    double velocity, double relVelocity, double desiredHeadway) const
{
    double sDis = _body->jamDistance() + velocity * desiredHeadway
        + velocity * relVelocity
            / (2
               * sqrt(_body->maxAcceleration() * (-_body->maxDeceleration())));
    return sDis;
}

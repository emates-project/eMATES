/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehiclePerceiver.cpp
 */
#include "VehiclePerceiver.hpp"
#include "AppMates.hpp"
#include "ClockerManager.hpp"
#include "CSNodeFast.hpp" // [EV]
#include "CSNodeNormal.hpp" // [EV]
#include "ForkNeighbors.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LaneShiftWindow.hpp"
#include "ODNode.hpp"
#include "RandomNumberGenerator.hpp"
#include "RelativeDirection.hpp"
#include "Vehicle.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleLaneChangePerceiver.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#include "VirtualLeader.hpp"
#include "Section.hpp"
#include "Signal.hpp"
#include "YellowDecision.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "ped/Pedestrian.hpp"
#include "ped/VehiclePedExt.hpp"
#include "ped/Zebra.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <algorithm>
#include <iostream>
#include <limits>
#include <utility>
#include <vector>
#include <typeinfo>
#include <cassert>
#include <AmuConverter.hpp>
#include <AmuPoint.hpp>
#include <AmuVector.hpp>

using namespace std;
using namespace amu::converter;
using namespace amu::geometry;
using namespace amu::math;
using LP = LanePosition;

//#define VEHICLE_RECOG_MEASURE_TIME

namespace
{
    // 車体前端で判定し、停止線上の丸め誤差は越境とみなさない [m]。
    // Use the front bumper. Ignore roundoff when stopped exactly on the line [m].
    bool pastStopLine(double room)
    {
        return room < -1e-8;
    }

    // 最大制動時に停止までの完了刻みで進む距離 [m]。更新後の速度で移動する。
    // Distance [m] under maximum braking over complete steps before rest.
    // Speed is updated before movement. Units are m and ms.
    double brakingTravel(double v, double b, double horizon, double dt)
    {
        const double t = floor(min(horizon, v / b) / dt) * dt;
        return t * (v - b * (t + dt) / 2);
    }

    double perceptionRange(const Vehicle* car)
    {
        const double speed = car->velocity(); // m/ms
        const double brake = -car->body()->maxDeceleration(); // m/ms²
        if (brake <= 0) return 50.;
        return max(50., speed * speed / (2 * brake)
            + speed * AppMates::getTimeManager().unit()
            + car->bodyLength() / 2 + car->body()->jamDistance());
    }

    double decisionDistance(const Vehicle* car, double speed) // m/s -> m
    {
        const auto& gv = AppMates::getGVManager();
        const double capacity = -car->body()->maxDeceleration() * 1.e6;
        const double brake = min(capacity, gv.getNumeric("YELLOW_NORMAL_DECELERATION"));
        if (brake <= 0) return 0.;
        return speed * gv.getNumeric("YELLOW_REACTION_TIME")
            + speed * speed / (2 * brake);
    }

    double signalRange(const Vehicle* car, double horizon)
    {
        // 減速中も信号を見失わないよう、車線の制限速度での判断距離を含める。
        // Keep sight of the signal under braking by including the decision
        // distance at the lane speed limit. Allow one observation step.
        const double speed = max(car->velocity() * 1000.,
                                 car->location()->lane()->speedLimit() / 3.6);
        return max(horizon, decisionDistance(car, speed) + car->bodyLength() / 2
                   + speed * AppMates::getTimeManager().unit() / 1000.);
    }

    // 旋回の仮想先行車を認知と予測で共有する。中心距離 [m]、速度 [m/ms]。
    // Share the turn leader geometry and speed between perception and forecast.
    double turnGap(const Vehicle* car, double centreDistance)
    {
        return centreDistance + 2 * car->bodyLength();
    }

    double turnSpeed(RelativeDirection turn)
    {
        return AppMates::getGVManager().getNumeric(
            turn == RD::RIGHT ? "VELOCITY_AT_TURNING_RIGHT"
                              : "VELOCITY_AT_TURNING_LEFT") / 3600.;
    }

    // 旋回の仮想先行車と経路上の実車で追従減速を共通に見積もる。
    // Predict braking behind either a virtual turn leader or a real car.
    double projectedBraking(const Vehicle* car, double speed, double target,
                            double gap, double headway)
    {
        const auto* body = car->body();
        const double desired = car->determiner()->calcSafetyDistance(
            speed, speed - target, headway);
        const double ratio = desired / gap;
        return max(body->maxDeceleration(),
                   min(0., body->maxAcceleration() * (1 - ratio * ratio)));
    }

    // 黄での越線予測だけ、選択済みの局所経路の最初の流出車線まで見る。
    // Only for yellow prediction, follow the selected path to its first exit
    // lane. Gap is bumper-to-bumper [m], including intervening connectors.
    const ObjectInLane* yellowLeader(const Vehicle* car, double& gap)
    {
        const auto* lane = car->location()->lane();
        const auto* front = lane->frontAgent(car);
        double offset = -car->distance() - car->bodyLength() / 2;
        if (!front)
        {
            const auto& path = car->localRoute()->localRoute();
            auto it = find(path.begin(), path.end(), lane);
            if (it == path.end() || it + 1 == path.end()
                || *(it + 1) != car->location()->nextLane())
                return nullptr;
            while (++it != path.end())
            {
                offset += lane->length();
                lane = *it;
                front = lane->tailAgent();
                if (front) break;
            }
        }
        if (front) gap = offset + front->distance() - front->bodyLength() / 2;
        return front;
    }

    bool mustBrake(const Vehicle* car, double room, ulint remaining,
                   RelativeDirection turn, const ObjectInLane* leader = nullptr,
                   double gap = 0)
    {
        double speed = car->velocity(); // m/ms
        if (speed <= 0) return true;
        const auto* body = car->body();
        if (speed * speed > -2 * body->maxDeceleration() * room) return false;
        if (room >= speed * remaining) return true;

        // 旋回と実前車への追従の強い方を各刻みで選ぶ。並列更新中の
        // 車線変更用の車間を読まず、通常の希望車頭時間 [ms] を使う。
        // Apply the stronger of turn and following braking per step. Use
        // normal headway [ms] since lane-change headways can change in parallel.
        const bool turning = turn == RD::LEFT || turn == RD::RIGHT;
        if (!turning && !leader) return false;
        const double target = turning ? max(0., turnSpeed(turn)) : 0.;
        const double headway = car->scene()->normalHeadway();
        const auto step = AppMates::getTimeManager().unit();
        double u = leader ? leader->velocity() : 0.;
        // 同じ旋回に向けた減速を、停止まで外挿しない。
        // Do not extrapolate braking for the same turn all the way to rest.
        const auto* front = turning ? dynamic_cast<const Vehicle*>(leader) : nullptr;
        const bool sameTurn = front && front->localRoute()->turning() == turn
            && (front->location()->intersection()
                || front->location()->section() == car->location()->section());
        const double floorSpeed = sameTurn && u > target ? target : 0.;
        while (remaining)
        {
            if (!leader && (speed <= target || room < target * remaining)) return false;
            const auto dt = min(step, remaining);
            double next = speed;
            if (turning && speed > target)
            {
                const double toTurn = turnGap(car, room + car->bodyLength() / 2);
                const double accel = projectedBraking(car, speed, target, toTurn, headway);
                next = max(target, speed + accel * dt);
            }
            if (leader)
            {
                if (gap <= 1.e-12) return true;
                const double accel = projectedBraking(car, speed, u, gap, headway);
                next = min(next, max(0., speed + accel * dt));
                u = max(floorSpeed, u + leader->accel() * dt);
                gap += (u - next) * dt;
            }
            speed = next;
            room -= speed * dt;
            remaining -= dt;
            if (room < 0) return false;
            if (room >= speed * remaining) return true;
        }
        return false;
    }

    bool mustBrake(const Vehicle* car, double room, const Signal* signal, int dir,
                   bool clearance)
    {
        auto& clock = AppMates::getTimeManager();
        const auto remaining = signal->yellowRemaining(dir, clock.time());
        const auto step = min(remaining, clock.unit());
        const auto turn = car->localRoute()->turning();
        const double v = car->velocity(), b = -car->body()->maxDeceleration();
        // 停止可能な間だけ見積もる。停止線から見ても追従範囲外なら除く。
        // Ignore a tail too far downstream to cause braking even at the line.
        if (clearance && b > 0 && v * v <= 2 * b * room)
        {
            double gap = 0;
            const auto* leader = yellowLeader(car, gap);
            if (leader && gap - room <= car->determiner()->calcSafetyDistance(
                    v, v, car->scene()->normalHeadway()))
            {
                // 自車線で追従中や遅い前車に追いつく場合は1刻み余裕を取る。
                // Keep one step in reserve. Bound simulation by one braking time.
                const bool closing = leader->velocity() < v;
                const auto horizon = remaining - step;
                if (room >= v * horizon && (gap <= room || closing)) return true;
                if (closing && b * horizon <= v)
                    return mustBrake(car, room, horizon, turn, leader, gap);
            }
        }
        const auto margin = car->accel() < 0 ? step : 0;
        return mustBrake(car, room, remaining - margin, turn);
    }

    // 黄なしで終わる矢印だけ、通常の停止判断距離を走る時間内で予見する。
    // Keep a short, speed-dependent horizon for arrows ending without yellow.
    // Use the same turning forecast and physical stopping limit as on yellow.
    bool anticipateArrowEnd(const Vehicle* car, double room, const Signal* signal,
                            int dir, RelativeDirection turn)
    {
        if (pastStopLine(room)) return false;
        auto& clock = AppMates::getTimeManager();
        const auto remaining = signal->unwarnedArrowRemaining(dir, turn.value(), clock.time());
        if (!remaining) return false;
        const double speed = max(car->velocity(), car->body()->maxAcceleration() * clock.unit());
        if (speed * remaining > decisionDistance(car, speed * 1000.) + speed * clock.unit())
            return false;
        return mustBrake(car, room, remaining, turn);
    }

    // 前端の余裕 [m] を使い、自車と交錯相手で同じ停止判断を行う。
    // Distances in m. Use the same decision for self and oncoming traffic.
    bool decideYellow(Vehicle* car, double room, const Signal* signal, int dir,
                      bool logit, bool clearance)
    {
        if (pastStopLine(room)) return false;
        const double speed = car->velocity() * 1000.; // m/s
        if (speed <= 0) return true;
        const double capacity = -car->body()->maxDeceleration() * 1.e6; // m/s²
        if (capacity <= 0 || speed * speed > 2 * capacity * room) return false;

        // 黄の間に前端が線を越せず、まだ止まれる場合は制動を始める。
        // Brake while feasible if the front cannot cross during this yellow.
        if (mustBrake(car, room, signal, dir, clearance)) return true;

        const auto& gv = AppMates::getGVManager();
        const double stop = decisionDistance(car, speed);
        if (!logit) return room >= stop;
        const auto seed = car->randomNumberGenerator()->seed();
        const double u = yellow::draw(seed, AppMates::getTimeManager().time());
        return u >= yellow::goProbability(room, stop, gv.getNumeric("YELLOW_LOGIT_BETA"));
    }
}

//======================================================================
VehiclePerceiver::VehiclePerceiver()
{
    _vehicle     = nullptr;
    _behavior    = nullptr;
    _body        = nullptr;
    _decision    = nullptr;
    _globalRoute = nullptr;
    _localRoute  = nullptr;
    _location    = nullptr;
    _scene       = nullptr;

    _yellowLogit = AppMates::getGVManager().getFlag("FLAG_YELLOW_LOGIT");
    _yellowClearance = AppMates::getGVManager().getFlag("FLAG_YELLOW_CLEARANCE");
    _checksCollisionStrictly
        = AppMates::getGVManager().getFlag("STRICT_COLLISION_CHECK");

#ifdef INCLUDE_PEDESTRIANS
    _pedExt = nullptr;
#endif //INCLUDE_PEDESTRIANS
}

//======================================================================
void VehiclePerceiver::setVehicle(
    Vehicle* vehicle, VehicleBehavior* behavior, VehicleBodyProperty* body,
    VehicleDecision* decision, VehicleGlobalRoute* globalRoute,
    VehicleLocalRoute* localRoute, VehicleLocation* location,
    VehicleScene* scene)
{
    _vehicle     = vehicle;
    _behavior    = behavior;
    _body        = body;
    _decision    = decision;
    _globalRoute = globalRoute;
    _localRoute  = localRoute;
    _location    = location;
    _scene       = scene;
}

//======================================================================
void VehiclePerceiver::preperceive()
{
    // 前ステップの仮想先行車をクリアする
    // Clear the virtual leaders in the previous step
    _scene->clear();
    if (_yellowLogit) _observeYellow();

#ifdef INCLUDE_PEDESTRIANS
    _vehicle->pedExt()->clearStatus();
#endif //INCLUDE_PEDESTRIANS
}

//======================================================================
void VehiclePerceiver::_observeYellow()
{
    // すべての車両の知覚に先立ち、自車だけの状態を更新する。
    // Publish the choice before the parallel perception pass.
    const auto* previous = _yellowSignal;
    _yellowSignal = nullptr;
    const auto* road = _location->section();
    if (!road || !_location->lane()) return;
    const auto* lane = _location->lane();
    const bool up = road->isUp(lane);
    const auto* node = road->intersection(up);
    const auto* signal = node->signal();
    if (!signal) return;
    const int dir = node->direction(road->intersection(!up));
    if (dir < 0 || signal->mainColor(dir) != SignalColor::MainState::YELLOW
        || node->permission(dir, _localRoute->turning(), _vehicle)
            != Signal::Permission::PERMISSION)
        return;

    const double distance = road->distanceToNext(lane, _location->distance());
    const double room = distance - _body->bodyLength() / 2;
    if (pastStopLine(room)) return;
    if (signal != previous)
    {
        // 早期の認知では停止可能性を毎回評価し、通常の知覚範囲で初めて
        // 判断を固定する。遠方での発見だけで抽選時刻を決めない。
        // Keep evaluating the deterministic preview at long range. Commit
        // to the shared choice only inside the ordinary perception horizon.
        if (distance >= perceptionRange(_vehicle)) return;
        _yellowStop = decideYellow(_vehicle, room, signal, dir, true, _yellowClearance);
    }
    else if (!_yellowStop && mustBrake(_vehicle, room, signal, dir, _yellowClearance))
    {
        // 待ち行列などで通過不能になったら再抽選せず停止する。
        // A queue can invalidate a go decision. Never draw a second time.
        _yellowStop = true;
    }
    _yellowSignal = signal;
}

//==============================================================================
bool VehiclePerceiver::stopsOnYellow(double room, const Signal* signal, int dir,
                                     bool opposingThrough) const
{
    if (pastStopLine(room)) return false;
    if (signal == _yellowSignal) return _yellowStop;
    // 遠方での停止予測は確定判断ではない。分割された進入路と同様に、
    // 現速で黄の間に到達できる対向直進車は車間判定の対象に残す。
    // A stop preview can change before the shared yellow choice. As on a
    // split approach, keep testing the gap if an opposing through car
    // can reach the line during yellow at its current speed.
    if (opposingThrough && _yellowLogit
        && room < _behavior->velocity()
            * signal->yellowRemaining(dir, AppMates::getTimeManager().time()))
        return false;
    return decideYellow(_vehicle, room, signal, dir, false, _yellowClearance);
}

//==============================================================================
void VehiclePerceiver::perceive()
{
    // [EV] 充電中もしくは充電待ちならskip
    VehicleEV* ev = dynamic_cast<VehicleEV*>(_vehicle);
    if (ev && (ev->isChargingInCS() || ev->isWaiting()))
    {
        return;
    }

    /*
     * 単路中で交差点との境界に近く，レーンの先頭で，速度ゼロの場合，
     * 一旦停止フラグを立てる
     *
     * If the car is near the boundary with the intersection on a
     * section, at the beginning of the lane, and the velocity is zero,
     * enable a pause flag.
     */
    if (_location->section()
        && _location->section()->distanceToNext(
               _location->lane(), _location->distance())
            < _body->bodyLength()
        && !(_location->lane()->frontAgent(_vehicle))
        && abs(_behavior->velocity()) < 1.0e-6 && _behavior->numPausing() == 0)
    {
        _behavior->incrementNumPausing();
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 仮想先行者の探索全般で用いる変数の決定
    // Determine variables used in general virtual leader searches
    const Intersection* nextInter = nullptr;
    const Intersection* prevInter = nullptr;
    if (_location->section())
    {
        nextInter = _location->section()->intersection(
            _location->section()->isUp(_location->lane()));
        prevInter = _location->section()->intersection(
            !(_location->section()->isUp(_location->lane())));
    }
    else
    {
        if (_localRoute->targetDirection() == LP::Center)
        {
            // 予定経路が守られている場合
            // In the case the planned route being kept
            if (_location->prevIntersection())
            {
                nextInter = const_cast<Intersection*>(_globalRoute->next(
                    _location->prevIntersection(), _location->intersection()));
            }
            else
            {
                nextInter = const_cast<Intersection*>(
                    _globalRoute->next(_location->intersection()));
            }
        }
        else
        {
            /*
             * 予定経路が守られていない場合
             *   通常，LocalRouteの最後から2つめには交差点内の最後の
             *   レーンが入っている
             *
             * In the case the planned route not being kept
             *   Usually the second to last lane in the LocalRoute is
             *   the last lane in the intersection.
             */
            const Lane* exitLane = _vehicle->localRoute()->previous(
                _vehicle->localRoute()->lastLane());
            if (exitLane && _location->intersection()->containsLane(exitLane))
            {
                nextInter = _location->intersection()->next(
                    _location->intersection()->direction(
                        exitLane->endConnector()));
            }
            else
            {
                nextInter = _location->intersection()->next(1);
            }
        }
        prevInter = _location->intersection();
    }

    // 次の交差点に進入できるか
    // Whether the car can enter the next intersection
    bool canEnterNextInter = true;

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 希望走行速度の決定
    // Determine desired velocity
    _determineDesiredVelocity();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 仮想先行車の取得
    // Get virtual leaders
    /**
     * @todo
     * エージェントは毎ステップ必要な全ての情報を
     * 正しく認知できることが前提となる
     * 見落としなどを実装するためにはこの関数の修正を想定
     */

    //------------------------------------------------------------------
    // 先行エージェント
    // Preceding agent
    // 前車と信号の両方に制動距離と1刻み分の余裕を確保する。
    // Look ahead at least a braking distance plus one tick for cars and lights.
    const double horizon = perceptionRange(_vehicle);
    _searchFrontAgent(horizon);

    //------------------------------------------------------------------
    /*
     * 前方単路の制限速度
     *   単路部の終端より30m以上手前であれば考慮しない
     *
     * Speed limit for the section ahead
     *   Not considered if the car is 30 m or more before the end of
     *   the section
     */
    if (_location->intersection()
        || (_location->section()->distanceToNext(
                _location->lane(), _location->distance())
            < 30))
    {
        _searchFrontSpeedLimit(30);
    }

    //------------------------------------------------------------------
    // 信号
    // Traffic light
    canEnterNextInter = !(_shouldStopBySignal(nextInter, prevInter, horizon));

    //------------------------------------------------------------------
    // 右左折時は先頭車になる前から，追従に加えて旋回・対向車に備える。
    // Keep following the leader, but prepare for a turn before becoming first.
    const auto* section = _location->section();
    const bool approach = section && canEnterNextInter;
    const bool first = approach && section->isHeadAgent(_vehicle, _location->lane());
    const auto turn = _localRoute->turning();
    double turnRange = 0; // [m]
    if (approach && (turn == RD::RIGHT || turn == RD::LEFT))
    {
        // 停止中の仮想先行車との希望車間に1ステップの移動距離を加える。
        // Braking cue from the same following law used for a stopped leader.
        const double v = _behavior->velocity();
        turnRange = max(horizon, _vehicle->determiner()->calcSafetyDistance(
            v, v, _scene->desiredHeadway()) + _body->bodyLength() / 2
            + v * AppMates::getTimeManager().unit());
    }
    const bool prepare = !first && turnRange > 0 && _behavior->velocity() > 1.e-6
        && section->distanceToNext(_location->lane(), _location->distance()) <= turnRange;
    if ((first || prepare) && !_vehicle->endsRoadLegAt(nextInter))
    {
        //--------------------------------------------------------------
        // 交錯レーン探索の準備
        // Preparing for collision lane search

        // 交差点内交錯レーン
        // Collision lanes in intersection
        vector<const Lane*> clInter;
        // 交差点内交錯レーンの上流の単路内レーン
        // Lanes within a section upstream of collision lanes
        vector<const Lane*> clSection;

        if (first && _location->lane()->length() - _vehicle->distance() <= horizon)
            _previewMerge(nextInter);
        if (first || turn == RD::RIGHT)
            nextInter->getCollisionLanes(
                _localRoute->lanesInIntersection(), clInter, clSection);

        //--------------------------------------------------------------
        // 交差点内交錯レーン
        // Collision lanes in intersection
        if (first)
            canEnterNextInter = !_shouldStopByCollisionInIntersection(nextInter, clInter);

        //--------------------------------------------------------------
        // 交差点内交錯レーンの上流の単路内レーン
        // Lanes within a section upstream of collision lanes
        if (canEnterNextInter && (first || turn == RD::RIGHT))
        {
            canEnterNextInter = !_shouldStopByCollisionInSection(
                nextInter, clSection, turnRange, !first);
        }

        //--------------------------------------------------------------
        // 交差点通過後の単路部の空きスペース
        // Space on the section after passing the intersection
        if (first && canEnterNextInter)
        {
            canEnterNextInter = !(_shouldStopByShortSpace());
        }

        //--------------------------------------------------------------
        if (canEnterNextInter)
        {
            // 転回時事前減速
            // Deceleration before turning
            _determineTurningVelocity();

#ifdef INCLUDE_PEDESTRIANS
            // 歩行者
            // Pedestrian
            if (first) _pedExt->searchPedestrian();
#endif //INCLUDE_PEDESTRIANS
        }
    }

    //------------------------------------------------------------------
    // 単路部内全車両の処理
    // Processing for all cars on a section
    if (_location->section())
    {
    }

    //------------------------------------------------------------------
    // 交差点内全車両の処理
    // Processing for all cars on a intersection
    else if (_location->intersection())
    {
        //--------------------------------------------------------------
        // 優先エージェント
        // Preferred agents
        _searchPreferentialAgentInIntersection();

#ifdef INCLUDE_PEDESTRIANS
        //--------------------------------------------------------------
        // 歩行者
        // Pedestrian
        _pedExt->searchPedestrian();
#endif //INCLUDE_PEDESTRIANS
    }
}

//======================================================================
void VehiclePerceiver::_determineDesiredVelocity()
{
    if (_location->section())
    {
        // 単路部の場合は制限速度
        // Speed limit for a section
        _scene->setVMax(
            _location->lane()->speedLimit() / 60.0 / 60.0); // [km/h]->[m/ms]
    }
    else
    {
        // 交差点の場合は抜けた先の単路部の制限速度
        // Speed limit of the section ahead in an intersection
        double vMax  = _localRoute->lastLane()->speedLimit() / 60.0 / 60.0;
        double vPref = vMax;

        Signal::Permission permission = _location->intersection()->permission(
            _location->intersection()->direction(
                _location->prevIntersection()));
        /**
         * @todo Intersection::permission に代替を検討
         */
        if (permission == Signal::Permission::CREEPING
            || permission == Signal::Permission::PAUSING)
        {
            // 信号が黄点滅や赤点滅の場合は徐行
            // Slow down in the traffic light is flashing yellow or red
            vPref = AppMates::getGVManager().getNumeric( //
                        "VELOCITY_CREEP")
                / 60.0 / 60.0;
        }
        if (_localRoute->turning() == RD::RIGHT)
        {
            // 右折時の走行速度
            // Velocity for turning right
            vPref = AppMates::getGVManager().getNumeric(
                        "VELOCITY_AT_TURNING_RIGHT")
                / 60.0 / 60.0;
        }
        else if (_localRoute->turning() == RD::LEFT)
        {
            // 左折時の走行速度
            // Velocity for turning left
            vPref = AppMates::getGVManager().getNumeric(
                        "VELOCITY_AT_TURNING_LEFT")
                / 60.0 / 60.0;
        }
        if (vPref < vMax)
        {
            _scene->setVMax(vPref);
        }
        else
        {
            _scene->setVMax(vMax);
        }
    }
}

namespace
{
// 局所経路の終端より先にある単路の分岐だけを扱う。出口から接続を
// 逆にたどる。車線変更を仮定せず、局所経路の再抽選もしない。
// At a section fork beyond the local plan, walk back from the intended
// exit using physical connectors only. Do not reroll a local route.
vector<const Lane*> approachBranches(const Vehicle& vehicle, const Lane* fork)
{
    const auto* approach = dynamic_cast<const Section*>(fork->parent());
    if (!approach || !approach->containsNextLane(fork)) return {};

    const auto* via = approach->intersection(approach->isUp(fork));
    const auto* from = approach->anotherIntersection(via);
    const auto* after = vehicle.globalRoute()->next(from, via);
    const auto* exit = after ? via->nextSection(after) : nullptr;
    const auto* station = dynamic_cast<const CSNodeFast*>(via);
    if (!exit || vehicle.endsRoadLegAt(via) || (station && !station->allowsPassage())
        || exit->entryRestriction(from, via, *vehicle.body()->type()))
    {
        return fork->nextLanes();
    }

    // 小さな車線集合を探索待ちと訪問済みの双方に使う。
    // Keep a small work list that doubles as the visited set.
    auto reachable = exit->lanesFrom(via);
    for (size_t i = 0; i < reachable.size(); ++i)
    {
        for (const auto* prev : reachable[i]->previousLanes())
        {
            if (prev == fork || (prev->parent() != via && prev->parent() != approach))
                continue;
            if (find(reachable.begin(), reachable.end(), prev) == reachable.end())
            {
                if (reachable.size() >= 512) return fork->nextLanes();
                reachable.push_back(prev);
            }
        }
    }
    vector<const Lane*> branches;
    for (const auto* lane : fork->nextLanes())
    {
        if (find(reachable.begin(), reachable.end(), lane) != reachable.end())
            branches.push_back(lane);
    }
    // 未解決なら分岐のどちらに進んでも列の末尾を見落とさない。
    // If the exit cannot be resolved yet, consider either branch.
    if (branches.empty()) return fork->nextLanes();
    return branches;
}
}

//======================================================================
void VehiclePerceiver::_searchFrontAgent(double threshold)
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_FRONTAGENT");
#endif //VEHICLE_RECOG_MEASURE_TIME

    const ObjectInLane* front = _location->lane()->frontAgent(_vehicle);
    if (front && _location->intersection()
        && dynamic_cast<const CSNodeBase*>(_location->intersection()))
    {
        // 構内待機・給電車は入庫時のレーンに登録されたまま。通過車線上の
        // 実前車だけを探し、入庫時の端数距離を車間として使わない。
        // Admitted EVs retain their arrival lane and residual distance for
        // bookkeeping. Follow the next road user, not the parked queue.
        while (const auto* ev = dynamic_cast<const VehicleEV*>(front))
        {
            if (!ev->isWaiting() && !ev->isChargingInCS()) break;
            front = _location->lane()->frontAgent(front);
        }
    }
    ForkNeighbors peers;
    if (_location->section())
        peers.observe(_vehicle, _location->lane(), -_location->distance());
    double offset = -_location->distance();
    if (!front)
    {
        const Lane* lane = _location->lane();
        double distance = lane->length() - _location->distance();
        // 複数の候補がある場合だけ、未探索の枝とその始点を保存する。
        // Allocate only for ambiguous forks. Each alternative carries its own offset.
        vector<pair<const Lane*, double>> pending;
        for (size_t step = 0; step < 512; ++step)
        {
            const Lane* next = nullptr;
            if (lane && distance < threshold)
            {
                // 移動側で確定済みの次車線、続いて局所経路を優先する。
                // Honor the movement already committed by the actor and the local plan.
                next = lane == _location->lane() ? _location->nextLane() : nullptr;
                if (!next) next = _localRoute->next(lane);
                if (!next && lane->nextLanes().size() > 1)
                {
                    const auto branches = approachBranches(*_vehicle, lane);
                    if (!branches.empty())
                    {
                        next = branches.front();
                        for (size_t i = 1; i < branches.size(); ++i)
                            pending.emplace_back(branches[i], distance);
                    }
                }
                if (!next) next = lane->nextStraightLane();
            }
            if (!next)
            {
                if (pending.empty()) break;
                next = pending.back().first;
                distance = pending.back().second;
                pending.pop_back();
            }
            lane = nullptr;
            const auto* parent = next->parent();
            if (typeid(*parent) == typeid(ODNode) || typeid(*parent) == typeid(CSNodeFast)
                || typeid(*parent) == typeid(CSNodeNormal)) continue;
            peers.observe(_vehicle, next, distance);
            if (const auto* tail = next->tailAgent())
            {
                if (tail != _vehicle && (!front
                    || distance + tail->distance() - tail->bodyLength() / 2
                       < offset + front->distance() - front->bodyLength() / 2))
                {
                    front = tail;
                    offset = distance;
                }
                continue;
            }
            lane = next;
            distance += lane->length();
        }
    }
    double gap = front ? offset + front->distance()
        - (front->bodyLength() + _body->bodyLength()) / 2 : 0;
    if (peers.ahead && (!front || peers.frontGap < gap))
    {
        front = peers.ahead;
        gap = peers.frontGap;
    }
    if (front)
    {
        _scene->addLeader(new VirtualLeader(
            gap, front->velocity(), VirtualLeader::VEHICLE_FRONT, "Vehicle ID:" + front->id()));
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_FRONTAGENT");
#endif //VEHICLE_RECOG_MEASURE_TIME
}

//======================================================================
void VehiclePerceiver::_searchFrontSpeedLimit(double threshold)
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_FRONTSPEEDLIMIT");
#endif //VEHICLE_RECOG_MEASURE_TIME

    // 現在のレーンの制限速度はすでに希望速度に反映されている
    // Speed limit of current lane is already obtained as desired speed
    double totalDistance = _location->lane()->length() - _location->distance();
    const Lane*       lookupLane   = _location->lane();
    const LaneBundle* lookupBundle = lookupLane->parent();

    while (totalDistance < threshold)
    {
        // 探索がレーン束を越える場合
        // When searching beyond laneBundle object
        if (!(lookupBundle->containsNextLane(lookupLane)))
        {
            lookupBundle = lookupBundle->nextBundle(lookupLane);
            // ODノードに到達したら探索を打ち切る
            // Stop searching when reached OD node
            if (typeid(*lookupBundle) == typeid(ODNode)
                || typeid(*lookupBundle) == typeid(CSNodeFast) // [EV]
                || typeid(*lookupBundle) == typeid(CSNodeNormal)) // [EV]
            {
                break;
            }
        }

        /*
         * 次の探索対象車線を決定する
         *   LocalRouteに含まれる車線を検索するが，それがない場合は
         *   lookupLaneの直進車線とする．
         *
         * Find the lane to search next
         *   Search for the lane included in LocalRoute, and if not
         *   search for the straight ahead lane of the lookupLane.
         */
        const Lane* nextLane = _localRoute->next(lookupLane);
        if (!nextLane)
        {
            nextLane = lookupLane->nextStraightLane();
        }
        lookupLane = nextLane;
        if (!lookupLane)
        {
            break;
        }

        /*
         * 対象車線制限速度が現在の速度よりも小さければ事前に減速
         *
         * If speed limit of the target lane s lower than that of
         * current lane, slow down in advance
         */
        if (lookupLane->speedLimit() / 3600.0
            < _behavior->velocity()) // [km/h]->[m/ms]
        {
            const VirtualLeader* leader = new VirtualLeader(
                totalDistance - _body->bodyLength() / 2,
                lookupLane->speedLimit() / 3600.0, VirtualLeader::SPEED_LIMIT,
                "Lane ID:" + lookupLane->id());
            _scene->addLeader(leader);
            break;
        }
        totalDistance += lookupLane->length();
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_FRONTSPEEDLIMIT");
#endif //VEHICLE_RECOG_MEASURE_TIME
}

//======================================================================
namespace
{
// 黄で止まれなかった直進車だけが、直後の1刻みで停止線を越える。
// Under maximum braking the front must pass in this tick and the rear must
// clear the entire connector before the end of all-red. Distances in m, time in ms.
bool clearsOnAllRed(const Vehicle* car, const Signal* signal, double room)
{
    auto& clock = AppMates::getTimeManager();
    const auto free = signal->allRedRemaining(clock.time());
    const double dt = clock.unit(), v = car->velocity();
    const double b = -car->body()->maxDeceleration();
    if (free <= dt || room < 0 || b <= 0 || (v - b * dt) * dt <= room) return false;
    const auto& lanes = car->localRoute()->lanesInIntersection();
    const auto* exit = car->localRoute()->lastLane();
    if (lanes.size() != 1 || lanes.front() != car->location()->nextLane()
        || lanes.front()->tailAgent() || !exit || exit->tailAgent()
        || exit->length() < car->bodyLength() + car->body()->jamDistance()
        || car->location()->lane()->frontAgent(car))
        return false;

    return brakingTravel(v, b, free - 1, dt)
        >= room + lanes.front()->length() + car->bodyLength();
}

// approach は進入側単路に達するまで nullptr。局所経路の先では
// 大域経路の出口につながるレーンだけをたどる。
// Keep approach null until the incoming section is reached. Beyond the
// local route, follow only lanes leading to the planned exit.
const Lane* nextSignalLane(
    const Vehicle& car, const Lane* lane, const Intersection* from,
    const Intersection* to, const Section*& approach)
{
    const auto* loc = car.location();
    const Lane* next = lane == loc->lane() ? loc->nextLane() : nullptr;
    if (!next) next = car.localRoute()->next(lane);
    if (approach)
    {
        if (!next) next = lane->nextStraightLane();
        return next && next->parent() == approach ? next : nullptr;
    }

    const int dir = from->direction(to);
    if (dir < 0) return nullptr;
    const auto* exit = from->nextSection(dir);
    if (!next)
    {
        for (const auto* branch : lane->nextLanes())
        {
            if (branch->parent() == exit || from->hasValidPath(branch, dir))
            {
                next = branch;
                break;
            }
        }
    }
    if (!next) return nullptr;
    if (next->parent() == exit) approach = exit;
    else if (next->parent() != from) return nullptr;
    return next;
}
}

//==============================================================================
bool VehiclePerceiver::_shouldStopBySignal(
    const Intersection* nextInter, const Intersection* prevInter,
    double threshold)
{
    bool isStopped          = false;
    bool isSearchContinuing = true;
    if (!nextInter)
    {
        return isStopped;
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_SIGNAL");
#endif //VEHICLE_RECOG_MEASURE_TIME

    // 次の交差点の信号
    // Traffic light at the next intersection
    int fromDir = nextInter->direction(prevInter);

    // 車両中心から次の停止線までを実レーン長 [m] で積算する。
    // Measure from the vehicle centre to each stop line along lanes [m].
    const Lane* lane = _location->lane();
    double distanceToSignal = lane->length() - _location->distance();
    const Section* approach = _location->section();
    const Intersection* lookupFrom = prevInter;
    const Intersection* lookupTo   = nextInter;
    // 同じ停止線までの認知距離は途中で単路を分割しても変えない。
    // Keep the signal horizon across short intermediate sections.
    const double range = signalRange(_vehicle, threshold);
    for (size_t step = 0; distanceToSignal < range && step < 512; ++step)
    {
        if (!approach || approach->containsNextLane(lane))
        {
            lane = nextSignalLane(*_vehicle, lane, lookupFrom, lookupTo, approach);
            if (!lane) break;
            distanceToSignal += lane->length();
            continue;
        }

        const Signal* signal = lookupTo->signal();
        if (signal)
        {
            // 局所経路の転回方向は、現在の単路から入る交差点だけに有効。
            // A downstream arrow governs the turn at that junction, not
            // the turn on the current connector or at an earlier junction.
            RelativeDirection rd = _localRoute->turning();
            if (lookupTo != nextInter || _location->intersection())
            {
                const auto* out = _globalRoute->next(lookupFrom, lookupTo);
                const int toDir = out ? lookupTo->direction(out) : -1;
                rd = toDir >= 0 ? lookupTo->relativeDirection(fromDir, toDir)
                                : RelativeDirection(RD::NONE);
            }
            const bool immediate = _location->section() && lookupTo == nextInter;
            double room = distanceToSignal - _body->bodyLength() / 2;
            auto permission = lookupTo->permission(fromDir, rd, _vehicle);
            // 実際の赤で停止した車線先頭だけに、青再発進の反応遅れを適用。
            // Observe the actual red before yellow or arrow-end anticipation.
            if (immediate && _scene->startDelay())
            {
                const auto* previous = _stoppedSignal;
                _stoppedSignal = nullptr;
                if (_behavior->velocity() == 0 && _location->tripLength() > 0
                    && !pastStopLine(room) && room <= _body->bodyLength()
                    && approach->isHeadAgent(_vehicle, _location->lane()))
                {
                    const auto color = signal->mainColor(fromDir);
                    const auto now = AppMates::getTimeManager().time();
                    if (color == SignalColor::MainState::RED
                        && permission == Signal::Permission::PROHIBITION)
                    {
                        _stoppedSignal = signal;
                        _lastRed = now;
                    }
                    else if (previous == signal && color == SignalColor::MainState::BLUE
                             && permission == Signal::Permission::PERMISSION
                             && now - _lastRed <= _scene->startDelay())
                    {
                        _stoppedSignal = signal;
                        _scene->holdStart();
                    }
                }
            }
            if (permission == Signal::Permission::PERMISSION)
            {
                const auto color = signal->mainColor(fromDir);
                if ((immediate && color == SignalColor::MainState::YELLOW
                     && stopsOnYellow(room, signal, fromDir))
                    || (color == SignalColor::MainState::RED
                        && anticipateArrowEnd(_vehicle, room, signal, fromDir, rd)))
                {
                    permission = Signal::Permission::PROHIBITION;
                }
            }
            if (_yellowClearance && immediate && rd == RD::STRAIGHT && room >= 0)
            {
                auto& clock = AppMates::getTimeManager();
                const double v = _vehicle->velocity(), b = -_body->maxDeceleration();
                if (b > 0 && v * v > 2 * b * room)
                {
                    if (permission == Signal::Permission::PERMISSION
                        && signal->mainColor(fromDir) == SignalColor::MainState::YELLOW)
                    {
                        _committedLane = lane;
                        _continuationTime = clock.time() + clock.unit();
                    }
                    else if (permission == Signal::Permission::PROHIBITION
                             && lane == _committedLane && clock.time() == _continuationTime
                             && signal->prevMainColor(fromDir) == SignalColor::MainState::YELLOW
                             && clearsOnAllRed(_vehicle, signal, room))
                        permission = Signal::Permission::PERMISSION;
                }
            }
            switch (permission)
            {

            case Signal::Permission::PROHIBITION:
            {
                //++++++++++++++++++++++++++++++++++++++++++++++++++++++
                if (immediate)
                {
                    // 前端が通過済みなら交差点を抜ける。下流の概算距離は
                    // 移動上限には使わず、直近の停止線だけを保護する。
                    // Clear a crossing already started. Only the immediate
                    // stop line is exact enough to bound this tick's travel.
                    if (pastStopLine(room))
                    {
                        break;
                    }
                    room = max(0., room);
                    _scene->limitMotion(room, MotionObservation::Bound::Signal, lookupTo->id());
                }
                const VirtualLeader* leader = new VirtualLeader(
                    room, 0, VirtualLeader::SIGNAL_RED,
                    "Intersection ID:" + lookupTo->id());
                _scene->addLeader(leader);

                /*
                 * 目前の交差点で停止する場合はフラグを立てる
                 *
                 * Enable a flag if stop at the intersection in front
                 * of the car
                 */
                if (lookupTo == nextInter)
                {
                    isStopped = true;
                }
                break;
            }

            case Signal::Permission::PERMISSION:
                //++++++++++++++++++++++++++++++++++++++++++++++++++++++
                // 進入許可あり（青信号）
                // Entry permitted (blue)
                break;

            case Signal::Permission::CREEPING:
            {
                //++++++++++++++++++++++++++++++++++++++++++++++++++++++
                // 徐行制限（黄点滅）
                // Slow down (flashing yellow)
                const VirtualLeader* leader = new VirtualLeader(
                    distanceToSignal + _body->bodyLength(),
                    AppMates::getGVManager().getNumeric("VELOCITY_CREEP") / 60
                        / 60,
                    VirtualLeader::SIGNAL_YELLOWBLINK,
                    "Intersection ID:" + lookupTo->id());
                _scene->addLeader(leader);
                isSearchContinuing = false;
                break;
            }
            case Signal::Permission::PAUSING:
            {
                //++++++++++++++++++++++++++++++++++++++++++++++++++++++
                // 一旦停止（赤点滅）
                // Pause (flashing red)
                if (_behavior->numPausing() > 0)
                {
                    // 一旦停止後は徐行
                    // Go slowly after paused
                    const VirtualLeader* leader = new VirtualLeader(
                        distanceToSignal + _body->bodyLength(),
                        AppMates::getGVManager().getNumeric("VELOCITY_CREEP")
                            / 60 / 60,
                        VirtualLeader::SIGNAL_REDBLINK_AFT,
                        "Intersection ID:" + lookupTo->id());
                    _scene->addLeader(leader);
                    isSearchContinuing = false;
                    break;
                }
                else
                {
                    // 一旦停止前は停止
                    // Stop before paused
                    const VirtualLeader* leader = new VirtualLeader(
                        distanceToSignal - _body->bodyLength() / 2, 0,
                        VirtualLeader::SIGNAL_REDBLINK_BEF,
                        "Intersection ID:" + lookupTo->id());
                    _scene->addLeader(leader);

                    /*
                     * 目前の交差点で停止する場合はフラグを立てる
                     *
                     * Enable a flag if stop at the intersection
                     * in front of the car
                     */
                    if (lookupTo == nextInter)
                    {
                        isStopped = true;
                    }
                    isSearchContinuing = false;
                    break;
                }
            }
            default:
                break;
            }
        }
        if (!isSearchContinuing)
        {
            break;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 更に前方を見るための処理
        // Processing to search further
        const Intersection* lookupTmp = lookupTo;
        lookupTo   = _globalRoute->next(lookupFrom, lookupTo);
        lookupFrom = lookupTmp;
        if (!lookupTo)
        {
            break;
        }

        approach = nullptr;
        fromDir = lookupTo->direction(lookupFrom);

        if (fromDir == -1)
        {
            break;
        }
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_SIGNAL");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return isStopped;
}

//======================================================================
namespace
{
// 交差点内の車体が通り過ぎるまで待つ境界 [m]。
// Distance at which an approaching car requires actual clearance [m].
constexpr double clearanceRange = 20.;
// 車体中心が停止線まで1車長を切ったときの従来の到達時間 [ms]。
// Existing arrival estimate [ms] within one vehicle length of the line.
constexpr double nearLineArrival = 3000.;

// 低速発進と走行中の右折に同じ交錯域を使う。
// Share the conflict geometry between a restart and an approaching right turn.
// Distances [m], times [ms], speeds [m/ms].
struct TurnStart
{
    double distance, speed, target, acceleration, gap, approachDecel;
    bool yellow;
    bool active() const { return target > 0 && acceleration > 0; }
    bool rolling() const { return speed > target; }

    // 自由走行加速 a(1-v/V) を積分し、発進からの走行距離を予測する。
    // Integrate the free-flow acceleration a(1-v/V) at the turn speed V.
    double travel(double ms) const
    {
        if (ms <= 0) return 0;
        const double tau = target / acceleration;
        return target * ms + (target - speed) * tau * expm1(-ms / tau);
    }

    // 入口1車長手前での車間判定の切替を、次の判断までの移動も含めて
    // 先読みする。停止距離は速度更新後に移動する本体と同じ刻み。
    // Preview the gap switch one length before entry, including one step
    // until the next decision. Match discrete motion for stopping distance.
    bool earlyYield(const Vehicle* car, double entryMs, double crossingMs,
                    double availableMs, double at, double rear) const
    {
        const double length = car->bodyLength();
        const double decel = -car->body()->maxDeceleration();
        if (decel <= 0) return false;
        const double dt = AppMates::getTimeManager().unit();
        const double stopping = brakingTravel(speed, decel, speed / decel, dt);
        if (stopping <= 0 || stopping > distance - length / 2) return false;

        const double before = distance - length;
        const bool nearSwitch = before >= 0 && before <= stopping + speed * dt;
        bool shortStop = stopping <= length;
        // 青で次の刻みに停止距離が1車長を切り得るなら直近判定を使う。
        // Keep the near-line rule if the stop can fit in one length next tick.
        if (approachDecel > 0 && (yellow || stopping > length + speed * dt))
        {
            // 旋回に向けた減速中は現速一定だと到着を早く見積もる。既知の減速
            // を旋回速度まで延長し、入口での車間と切替時の速度を確認。
            // While slowing for a turn, coasting can overestimate the available gap.
            // Continue the observed braking down to turn speed to predict
            // entry time and speed at the one-length switch.
            const double b = min(approachDecel, decel);
            const auto speedAt = [&](double metres) {
                return sqrt(max(target * target, speed * speed - 2 * b * metres));
            };
            const double u = speedAt(distance);
            const double time = (speed - u) / b;
            const double arrival = time + (distance - (speed + u) * time / 2) / u;
            if (entryMs < arrival + gap) return true;
            if (nearSwitch && !shortStop)
            {
                const double w = speedAt(before);
                shortStop = brakingTravel(w, decel, w / decel, dt) <= length;
            }
        }
        if (!nearSwitch || !shortStop || entryMs >= before / speed + nearLineArrival + gap)
            return false;

        // 旋回速度まで最大減速しても、車間と後端通過を確保できれば進む。
        // Retain a usable gap if braking to turn speed still lets the
        // vehicle reach the crossing in time and clear it with its rear.
        const auto travel = [&](double ms) {
            return target * ms + brakingTravel(speed - target, decel, max(0., ms), dt);
        };
        return travel(crossingMs - gap) < at || travel(availableMs) < rear;
    }
};

// 出口の停止列に自車長と停止車間を確保できない対向車。
// A stopped opponent cannot enter while a standing queue fills its exit.
bool standingExitQueue(const Vehicle* car)
{
    if (car->velocity() >= 1.e-6 || car->localRoute()->turning() != RD::STRAIGHT)
        return false;
    const auto* exit = car->localRoute()->lastLane();
    const auto* tail = exit ? exit->tailAgent() : nullptr;
    return tail && tail->velocity() < 1.e-6
        && tail->distance() - tail->bodyLength() / 2
               < car->bodyLength() + car->body()->jamDistance();
}

struct Crossing
{
    bool projected = false;
    bool blocked = false;
    double first = -1; // First centreline intersection [m]
    double begin = numeric_limits<double>::max(); // Front reaches crossing [m]
    double end   = -1; // Rear clearance station on the crossing lane [m]
};

Crossing crossingArea(const Vehicle* entering, const Lane* crossing,
                      const ObjectInLane* other, bool includeWidth = true,
                      const TurnStart* start = nullptr, double approach = 0,
                      double inside = 0)
{
    Crossing area;
    double travelled = 0;
    for (const auto* path : entering->localRoute()->lanesInIntersection())
    {
        const double offset = travelled;
        if (start) travelled += path->length();
        AmuPoint cp;
        if (!path->createIntersectionPoint(crossing->lineSegment(), &cp))
            continue;

        const double along = crossing->lineSegment()->pointBegin().distance(cp);
        if (area.first < 0) area.first = along;
        if (!includeWidth) break;

        // 同じ端点を共有する分岐・合流は従来の判定に任せる。
        // Keep the existing rules for diverges and merges at shared connectors.
        if (path->beginConnector() == crossing->beginConnector()
            || path->endConnector() == crossing->endConnector())
            continue;

        const double own = path->lineSegment()->pointBegin().distance(cp);
        const auto a = path->directionVector(own);
        const auto b = crossing->directionVector(along);
        const double scale = hypot(a.x(), a.y()) * hypot(b.x(), b.y());
        const double cross = abs(a.x() * b.y() - a.y() * b.x());
        if (cross <= 1e-8 * scale) continue;

        // 交錯角に応じて両車の半幅を投影。交錯車線の終端で打ち切る。
        // Project both half widths onto the crossing lane, bounded by its end.
        // For perpendicular paths only the entrant's half width contributes.
        const double dot = abs(a.x() * b.x() + a.y() * b.y());
        const double margin = (entering->bodyWidth() * scale
                               + other->bodyWidth() * dot) / (2 * cross);
        area.begin = min(area.begin, along - margin);
        area.end = max(area.end, min(crossing->length(), along + margin));
        if (start)
        {
            // レーンごとの距離を累積し、どの交錯点でも前後端を重ねない。
            // Accumulate path lengths and test every conflict on both paths.
            const double at = start->distance + offset + own;
            // 直近判定は入口基準。交錯点の位置だけに手前の内部レーン長を足す。
            // Only the conflict distance includes preceding internal lanes.
            // The clearance threshold stays relative to the entrance.
            const double opposite = approach + inside + along;
            const double rear = at + entering->bodyLength() / 2
                + (other->bodyWidth() * scale + entering->bodyWidth() * dot) / (2 * cross);
            const double front = opposite - other->bodyLength() / 2 - margin;
            const double v = other->velocity();
            // 対向車の直近判定を発動させる前に後端が交錯域から出ること。
            // Clear before the opponent has to react to an occupied conflict.
            const double available = min(front, approach - clearanceRange);
            if (start->rolling())
            {
                // 直近判定から制動しては停止線に間に合わない対向車を先読み。
                // 入口までは現速、交錯域の後端通過までは旋回速度を使う。
                // A fast opponent cannot stop once it enters the clearance zone.
                // Use approach speed to the entrance and turn speed until the rear
                // clears. Only add a reason to yield, never waive the usual gap.
                const auto* car = dynamic_cast<const Vehicle*>(other);
                const double brake = car ? -car->body()->maxDeceleration() : 0;
                if (brake <= 0 || v * v <= 2 * brake
                        * (clearanceRange - other->bodyLength() / 2))
                    continue;
                const double clear = start->distance / start->speed
                    + (rear - start->distance) / start->target;
                if (clear <= available / v
                    && !start->earlyYield(entering, approach / v, opposite / v,
                                          available / v, at, rear))
                    continue;
                area.projected = area.blocked = true;
                break;
            }
            area.projected = true;
            if (start->travel(opposite / v - start->gap) < at
                || start->travel(available / v) < rear)
            {
                area.blocked = true;
                break;
            }
        }
    }
    return area;
}

// 交錯車が最大制動しても後端が先に抜けるときだけ停止線へ近づく。
// Approach the line only if even a braking vehicle will clear first.
// Distances [m], speeds [m/ms], acceleration [m/ms²], time [ms].
bool canPrepareStart(const Vehicle* car, const ObjectInLane* other,
                     double room, double remaining)
{
    const auto* crossing = dynamic_cast<const Vehicle*>(other);
    if (!crossing || remaining > crossing->bodyLength()) return false;
    const double v = car->velocity(), u = crossing->velocity();
    const double a = car->body()->maxAcceleration();
    const double b = -car->body()->maxDeceleration();
    const double brake = -crossing->body()->maxDeceleration();
    if (u <= 0 || a <= 0 || b <= 0 || brake <= 0) return false;

    // 速度更新後に移動する。加速中も停止線手前で停止可能な刻みだけ使う。
    // Find the last full tick for which even maximum acceleration leaves
    // enough braking room: v*t + a*t*(t+dt)/2 + (v+a*t)^2/(2*b) <= room.
    const double dt = AppMates::getTimeManager().unit();
    const double slack = room - v * v / (2 * b);
    if (slack <= 0) return false;
    const double k = 1 + a / b;
    const double p = k * v + a * dt / 2;
    const double horizon = 2 * slack / (p + sqrt(p * p + 2 * k * a * slack));
    return brakingTravel(u, brake, horizon, dt) >= remaining;
}

// 最大制動でも車両中心が交差点に入るか。前端だけ進入した車に限る。
// A vehicle straddling the line whose centre cannot stop short [m, ms].
bool cannotStopBeforeEntry(const Vehicle* car, const Section* road, const Lane* lane)
{
    const double centre = road->distanceToNext(lane, car->distance());
    const double v = car->velocity(), b = -car->body()->maxDeceleration();
    const double dt = AppMates::getTimeManager().unit();
    return centre < car->bodyLength() / 2 && b > 0
        && brakingTravel(v, b, v / b, dt) > centre;
}

// 予定経路と通行規制・信号のすべてが合う場合に限り先読みする。
// Only project a permitted movement along the actual route.
bool projectsThrough(const Vehicle* car, const Intersection* node, int in,
                     int out, double room)
{
    const auto* from = node->next(in);
    const auto* exit = node->nextSection(out);
    if (!exit || car->endsRoadLegAt(node)
        || car->globalRoute()->next(from, node) != node->next(out)
        || exit->entryRestriction(from, node, *car->body()->type()))
        return false;
    const auto* signal = node->signal();
    if (!signal || pastStopLine(room)) return true;
    const auto turn = node->relativeDirection(in, out);
    const auto permission = node->permission(in, turn, nullptr);
    if (permission != Signal::Permission::PERMISSION
        && permission != Signal::Permission::CREEPING)
        return false;
    if (signal->mainColor(in) != SignalColor::MainState::YELLOW) return true;

    // 局所の黄判断は直近のみ。遠方には現在の旋回・乱数を流用しない。
    // A distant yellow has no committed choice yet. Only check reachability
    // before the end of yellow at the current speed.
    const auto* loc = car->location();
    const auto* road = loc->section();
    if (road && road->intersection(road->isUp(loc->lane())) == node)
        return !car->perceiver()->stopsOnYellow(room, signal, in, turn == RD::STRAIGHT);
    const auto now = AppMates::getTimeManager().time();
    return room < car->velocity() * signal->yellowRemaining(in, now);
}

// 交差点間が短い場合に，対向直進の連続した車線を遡る。
// Trace a continuous straight approach. A projected arrival is only a
// braking cue, never a crossing reservation. Range [m], latest arrival [ms].
const Vehicle* upstreamOpponent(
    const Vehicle* turning, const Intersection* target, const Lane* entry,
    int dir, double range, double latest, const TurnStart& start,
    const Lane* through = nullptr)
{
    // 分岐を列挙せず，環状経路でも探索量を制限する。
    // Bound work even on cycles. Do not enumerate branches behind a fork.
    if (entry->length() >= range) return nullptr;
    const auto a = entry->directionVector();
    constexpr size_t maxSteps = 32;
    const Lane* path[maxSteps];
    const Lane* lane = entry;
    double distance = entry->length();
    size_t count = 0;
    // 隣の専用車線に到着した先頭車も、変更前から同じ進路検査に通す。
    // Keep the visible head of an adjacent feeder in the prediction until
    // it shifts. Never look past it for an earlier upstream opponent.
    const Vehicle* car = through ? entry->headVehicle() : nullptr;
    while (!car && distance < range && count < maxSteps
           && !lane->previousLanes().empty())
    {
        path[count++] = lane;
        lane = lane->previousStraightLane();
        if (!lane || lane == entry || lane->parent() == target) break;
        // 二枝交差点では屈曲部も直進とみなされるので偏角45度未満に限定。
        // A two-arm bend may count as straight. Project only within 45 degrees.
        const auto b = lane->directionVector();
        if (a.x() * b.x() + a.y() * b.y() <= abs(a.x() * b.y() - a.y() * b.x()))
            break;
        const auto* via = dynamic_cast<const Intersection*>(lane->parent());
        if (via && dynamic_cast<const ODNode*>(via)
            && !dynamic_cast<const CSNodeFast*>(via))
            break;
        if (via && via->relativeDirection(lane) != RD::STRAIGHT) break;
        distance += lane->length();
        car = lane->headVehicle();
    }
    if (!car) return nullptr;

    distance -= car->distance();
    if (car == turning || car->behavior()->sleepDuration() > 0
        || car->velocity() <= 1.e-6 || distance > range
        || (!start.active() && distance / car->velocity() >= latest))
        return nullptr;

    // 先頭車の既知の走行レーンと途中の信号を順に照合する。
    // Only the first car is visible. Check its lane plan and each signal.
    double room = lane->length() - car->distance() - car->bodyLength() / 2;
    while (count)
    {
        const auto* next = path[--count];
        const auto* plan = lane == car->location()->lane()
            ? car->location()->nextLane() : nullptr;
        if (!plan) plan = car->localRoute()->next(lane);
        if (plan && next != plan) return nullptr;
        const auto* node = dynamic_cast<const Intersection*>(next->parent());
        if (node && lane->parent() != node
            && !projectsThrough(car, node, next->beginDirection(),
                                next->endDirection(), room))
            return nullptr;
        room += next->length();
        lane = next;
    }

    // 直近の交差点の転向とは別に，対象交差点の行先と交錯を確認。
    // The local turn can belong to an earlier node. Check the target exit.
    const auto* out = car->globalRoute()->next(target->next(dir), target);
    const int exit = out ? target->direction(out) : -1;
    if (exit < 0 || !projectsThrough(car, target, dir, exit, room)) return nullptr;
    const auto turn = target->relativeDirection(dir, exit);
    if (turn != RD::STRAIGHT && turn != RD::LEFT) return nullptr;
    // 対向車が隣の専用車線に入っても、直進に車線変更が必要なら追う。
    // A through car entering a turn-only lane must change lanes before
    // this junction. Do not project a shift if it can keep its lane.
    if (through)
    {
        if (turn != RD::STRAIGHT) return nullptr;
        for (const auto* branch : entry->nextLanes())
            if (branch->parent() == target && branch->endDirection() == exit)
                return nullptr;
        // 最大制動でも車線変更が間に合わない車を直進扱いしない。
        // Once even full braking leaves no time to start and finish a
        // shift, the adjacent head cannot enter on the through lane.
        const auto* section = car->location()->section();
        if (lane == entry && section && !car->decision()->isLaneChangeActive())
        {
            const double dt = AppMates::getTimeManager().unit();
            const double lateral
                = AppMates::getGVManager().getNumeric("ERROR_VELOCITY") / 3600.;
            const LaneShiftWindow window(section->laneWidth(), lateral, dt,
                                         car->body()->maxAcceleration());
            const double brake = -car->body()->maxDeceleration();
            if (window.steps < 0
                || (brake > 0 && brakingTravel(car->velocity(), brake,
                                               window.steps * dt, dt) >= distance))
                return nullptr;
        }
    }
    const Lane* across = through ? through : entry;
    const auto* planned = car->localRoute()->next(across);
    for (const auto* branch : across->nextLanes())
    {
        if (planned && planned != branch) continue;
        if (branch->parent() != target || branch->endDirection() != exit) continue;
        const bool predict = start.active() && turn == RD::STRAIGHT;
        const auto area = crossingArea(turning, branch, car, predict,
                                       predict ? &start : nullptr, distance);
        if (area.projected ? area.blocked
            : area.first >= 0 && distance / car->velocity() < latest) return car;
    }
    return nullptr;
}
}

bool VehiclePerceiver::_shouldStopByCollisionInIntersection(
    const Intersection* nextInter, const vector<const Lane*>& clInter)
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_CLINTER");
#endif //VEHICLE_RECOG_MEASURE_TIME

    bool isStopped = false;
    const double distance = _location->section()->distanceToNext(
        _location->lane(), _location->distance());
    const double room = distance - _body->bodyLength() / 2;
    const bool checkClearance = nextInter->signal() && !pastStopLine(room);

    // 停止線直前では実際の通過を待ち、遠方では到達時刻を比較する。
    // Near the line require actual clearance. Further upstream compare
    // the arrival and clearance times in ms. Keep the 20 m approach rule.
    const auto heldBy = [&](const Lane* lane, const ObjectInLane* other,
                            bool downstream) {
        const auto area = crossingArea(_vehicle, lane, other, checkClearance);
        const double rear = other->distance() - other->bodyLength() / 2;
        double remaining;
        if (area.end >= 0)
        {
            remaining = area.end - rear - (downstream ? lane->length() : 0);
            if (remaining <= 0) return false;
        }
        else
        {
            // 信号なし又は交錯領域がなければ従来の中心線判定を維持。
            // Retain the centreline rule outside signalized crossings.
            if (downstream || (area.first >= 0 && area.first < rear)) return false;
            remaining = nextInter->distanceToNext(lane, other->distance());
        }

        double arrival = 0;
        if (distance >= clearanceRange)
        {
            arrival = _behavior->velocity() > 1.0e-6
                ? (area.end >= 0 ? room : distance) / _behavior->velocity()
                : 100000.;
        }
        const double clearance = other->velocity() < 1.0e-6
            ? 100000. : remaining / other->velocity();
        if (arrival >= clearance) return false;

        if (area.end >= 0)
        {
            // 発進準備中も後端が実際に抜けるまで停止線は越えない。
            // Keep the stop-line bound until the rear actually clears.
            _scene->limitMotion(room, MotionObservation::Bound::Conflict, other->id());
            if (distance < clearanceRange
                && canPrepareStart(_vehicle, other, room, remaining))
                return false;
        }
        // 右折待ちの前端の張り出しを、交錯車の進入後も発進余地にしない。
        // Continue to exclude the turner's overhang from its available
        // space when the vehicle it yields to enters the junction.
        const bool waitingTurn = area.first >= 0 && _localRoute->turning() == RD::RIGHT;
        _scene->addLeader(new VirtualLeader(
            waitingTurn ? max(0., room) : room, 0, VirtualLeader::VEHICLE_CLINT,
            "Vehicle ID:" + other->id()));
        return true;
    };

    for (const auto* lane : clInter)
    {
        // 中心が流出しても後端が交錯領域に残る場合がある。
        // The centre may already be on a successor while the rear still
        // occupies the crossing. Only follow the actual movement.
        if (checkClearance)
        {
            for (const auto* exit : lane->nextLanes())
            {
                const auto* tail = exit->tailVehicle();
                if (tail && tail->location()->prevLane() == lane
                    && tail->distance() < tail->bodyLength() / 2
                    && heldBy(lane, tail, true))
                {
                    isStopped = true;
                    break;
                }
            }
            if (isStopped) break;
        }
        for (const auto* agent = lane->tailAgent(); agent;
             agent = lane->frontAgent(agent))
        {
            if (agent != _vehicle && heldBy(lane, agent, false))
            {
                isStopped = true;
                break;
            }
            if (!_checksCollisionStrictly) break;
        }
        if (isStopped) break;
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_CLINTER");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return isStopped;
}

//======================================================================
bool VehiclePerceiver::_shouldStopByCollisionInSection(
    const Intersection* nextInter, const vector<const Lane*>& clSection,
    double turnRange, bool preview)
/*
 * 単路部内を走行中で，交差点内で他車と交錯する可能性のある車両が
 * 交差点手前で停止するかどうかの判定は以下の手順に従う
 *
 * 0. 交差点内交錯レーンの上流にある単路部内のレーンは取得済みである．
 * 1. 取得した単路内レーンについて，それぞれの先頭車両を取得する．
 * 2. 自車と交錯単路内レーンの先頭車両との位置関係および進行方向
 *    （ウィンカーで判別）から道を譲るべきかどうか判定する．
 * 3. 道を譲ると判定され，実際に該当交差点に到達するまでの時間差が
 *    小さい場合に減速し停止する．相手よりもじゅうぶん早く交差点を
 *    通過できる場合は優先関係を無視する．
 *
 * Follow the procedure below to determine whether a car that is
 * traveling on a section and may collide another car at an intersection
 * should stop before the intersection.
 *
 * 0. The lanes in the section upstream of the collision lanes in the
 *    intersection has already been obtained.
 * 1. Obtain the front car for each obtained lanes in the section.
 * 2. Determine whether to give way based on the positional relationship
 *    between the subject car and the front cars on the obtained lanes
 *    and the direction (determined by the blinker).
 * 3. If determined to give way and if the time difference to actually
 *    reach the intersection is small, the subject car decelerates and
 *    stops. Ignore the priority relationship if the subject car can
 *    pass sufficiently earlier than the opponent.
 */
{
    bool isStopped = false;

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_CLSECT");
#endif //VEHICLE_RECOG_MEASURE_TIME

    // 自分の進入方向
    // Approach direction of the subject car
    int thisDir = nextInter->direction(_location->section());

    // ギャップアクセプタンス
    // Gap acceptance threshold
    double gap
        = AppMates::getGVManager().getNumeric("GAP_ACCEPTANCE_VEHICLE_CROSS")
        * 1000; // [s]->[ms]

    const double distance = _location->section()->distanceToNext(
        _location->lane(), _location->distance());
    const double ownRoom = distance - _body->bodyLength() / 2;
    // 交錯点予測を使わないときの従来の進入時間 [ms]。
    // Legacy entry time for movements without a conflict projection [ms].
    const double thisTti = distance < _body->bodyLength() ? nearLineArrival
        : _behavior->velocity() > 1.e-6 ? distance / _behavior->velocity() : 100000.;
    const bool launching = !preview && _localRoute->turning() == RD::RIGHT
        && distance < _body->bodyLength() + _body->jamDistance();
    // 信号交差点の直近判定に備え、先頭車になる前から旋回時間を見込む。
    // Preview the signalized crossing even before becoming first in the lane.
    const bool approaching = _localRoute->turning() == RD::RIGHT && nextInter->signal()
        && ownRoom >= 0 && distance <= turnRange;
    double crossingSpeed = 0;
    if ((launching || approaching) && _localRoute->lastLane())
    {
        const double speed = min(turnSpeed(_localRoute->turning()),
            min(_location->lane()->speedLimit(), _localRoute->lastLane()->speedLimit()) / 3600.);
        if (_behavior->velocity() > speed ? approaching : launching)
            crossingSpeed = speed;
    }
    // 先行車の後ろで旋回速度をまたいでも、停止余地のあるうちに
    // 入口1車長手前の譲り判定を先読みする。
    // A queued turn can cross the turn-speed threshold while following.
    // Preview the one-length entry rule while braking is still feasible.
    bool queued = false;
    if (approaching && _behavior->velocity() > 1.e-6 && _body->maxDeceleration() < 0)
    {
        const double v = _behavior->velocity(), b = -_body->maxDeceleration();
        const double dt = AppMates::getTimeManager().unit();
        const double stop = brakingTravel(v, b, v / b, dt);
        if (distance <= _body->bodyLength() + stop + v * dt)
        {
            // 先行車後端が停止線の先に1台分の空間を残したら通常の判定。
            // Resume ordinary gap choice once a vehicle fits beyond the line.
            const double space = ownRoom + _body->bodyLength() + _body->jamDistance();
            for (const auto* leader : _scene->leaders())
            {
                if (leader->vlType() == VirtualLeader::VEHICLE_FRONT
                    && leader->distance() < space)
                {
                    queued = true;
                    break;
                }
            }
        }
    }
    const TurnStart start{distance, _behavior->velocity(), crossingSpeed,
                          _body->maxAcceleration(), gap,
                          approaching ? max(0., -_vehicle->accel()) : 0.,
                          approaching && nextInter->signal()->mainColor(thisDir)
                                  == SignalColor::MainState::YELLOW};
    const bool clearing = nextInter->signal() && pastStopLine(ownRoom)
        && nextInter->permission(thisDir, _localRoute->turning(), nullptr)
            == Signal::Permission::PROHIBITION;

    for (unsigned int i = 0; i < clSection.size(); i++)
    {
        // 相手の進入方向
        // Approach direction of the opponent car
        int thatDir = nextInter->direction(clSection[i]->endConnector());
        assert(thatDir != -1);

        const Vehicle* headVehicle = clSection[i]->headVehicle();
        const bool opposing = _localRoute->turning() == RD::RIGHT
            && nextInter->relativeDirection(thisDir, thatDir) == RD::STRAIGHT;
        if ((preview || !headVehicle) && !opposing) continue;
        if (opposing && !pastStopLine(ownRoom) && distance <= turnRange
            && !AppMates::getGVManager().getFlag("DEBUG_FLAG_IGNORE_YIELDING"))
        {
            // Account for the distance an approaching opponent can cover in the gap.
            const double speed = clSection[i]->speedLimit() / 3600.;
            double range = turnRange + gap * speed;
            if (start.active())
            {
                // 分割地点が近くても、発進と通過に必要な時間分を遡る。
                // Cover the entire turn and startup lag even on split approaches.
                double length = distance + _body->bodyLength() / 2;
                for (const auto* path : _localRoute->lanesInIntersection())
                    length += path->length();
                range = max(range, speed * (length / start.target
                    + start.target / start.acceleration + gap));
            }
            // 上流の予測だけで停止車が遠方の低速車を待ち続けないようにする。
            // Cap the upstream forecast for a slow turner by a restart from
            // rest. Accelerate to turn speed then cruise. Keep the existing
            // near-line allowance [ms]. Immediate conflicts still take priority.
            double arrival = thisTti;
            const double target = turnSpeed(_localRoute->turning());
            const double accel = _body->maxAcceleration();
            if (target > _behavior->velocity() && accel > 0)
            {
                const double restart = distance / target + target / (2 * accel);
                arrival = min(arrival, max(nearLineArrival, restart));
            }
            const auto* entry = clSection[i];
            const Vehicle* other = headVehicle ? nullptr : upstreamOpponent(
                _vehicle, nextInter, entry, thatDir, range, arrival + gap, start);
            // 隣の専用車線から、譲って減速した先頭車の前に入る直進車も確認。
            // A driver making space can lose the lead to a through driver
            // merging from an adjacent turn-only lane.
            const double v = _behavior->velocity(), brake = -_body->maxDeceleration();
            if (!other && entry->length() < range && brake > 0 && v * v <= 2 * brake * ownRoom)
            {
                const double mid = entry->length() / 2;
                for (const auto* side : {entry->rightLane(mid), entry->leftLane(mid)})
                {
                    if (!side || side->parent() != entry->parent()
                        || nextInter->direction(side->endConnector()) != thatDir) continue;
                    if (headVehicle)
                    {
                        const auto* merging = side->headVehicle();
                        if (!merging || side->length() - merging->distance()
                                >= entry->length() - headVehicle->distance())
                            continue;
                    }
                    other = upstreamOpponent(_vehicle, nextInter, side, thatDir,
                                             range, arrival + gap, start, entry);
                    if (other) break;
                }
            }
            if (other)
            {
                _scene->addLeader(new VirtualLeader(
                    ownRoom, 0, VirtualLeader::VEHICLE_CLSEC, "Vehicle ID:" + other->id()));
                isStopped = true;
                break;
            }
        }
        if (!headVehicle || headVehicle == _vehicle) continue;

        // 赤でも進路に対応する矢印があれば交錯相手となる。
        // A red main light can still permit the opposing movement by arrow.
        const auto thatPermission = nextInter->permission(
            thatDir, headVehicle->localRoute()->turning(), nullptr);
        if (thatPermission == Signal::Permission::PAUSING)
        {
            continue;
        }
        const auto* signal = nextInter->signal();
        if (thatPermission == Signal::Permission::PROHIBITION
            || (signal && signal->mainColor(thatDir) == SignalColor::MainState::YELLOW))
        {
            // 切替時に前端が進入済みなら中心が入るまで見落とさない。
            // Account for a committed front until the center enters.
            const double room = nextInter->nextSection(thatDir)->distanceToNext(
                clSection[i], headVehicle->distance()) - headVehicle->bodyLength() / 2;
            const bool opposingThrough = _localRoute->turning() == RD::RIGHT
                && headVehicle->localRoute()->turning() == RD::STRAIGHT
                && nextInter->relativeDirection(thisDir, thatDir) == RD::STRAIGHT;
            if (thatPermission == Signal::Permission::PROHIBITION
                    ? !pastStopLine(room)
                    : headVehicle->perceiver()->stopsOnYellow(
                          room, signal, thatDir, opposingThrough))
            {
                continue;
            }
        }

        // 前端だけ進入済みの交錯車は、休止しても再発進しうる。
        // Keep braking for a committed front during its temporary sleep.
        // Do not reverse priority after both fronts crossed the line.
        const bool prohibited = thatPermission == Signal::Permission::PROHIBITION;
        if (!preview && signal && !pastStopLine(ownRoom)
            && (prohibited || headVehicle->behavior()->sleepDuration() > 0
                // 発進直前に対向右折車の進入が避けられなければ交錯を確認。
                // Check committed opposing turns before restarting at the line.
                || (_behavior->velocity() == 0 && ownRoom <= _body->jamDistance()
                    && _localRoute->turning() == RD::STRAIGHT
                    && headVehicle->localRoute()->turning() == RD::RIGHT
                    && nextInter->relativeDirection(thisDir, thatDir) == RD::STRAIGHT
                    && cannotStopBeforeEntry(headVehicle, nextInter->nextSection(thatDir),
                                             clSection[i]))))
        {
            const double room = nextInter->nextSection(thatDir)->distanceToNext(
                clSection[i], headVehicle->distance()) - headVehicle->bodyLength() / 2;
            // 出口閉塞中の直進車が交錯域の手前なら、右折発進を妨げない。
            // Keep the normal restart rule when the through car is stuck
            // short of the conflict. Never waive the phase-change guard.
            const bool blocked = !prohibited && launching && standingExitQueue(headVehicle);
            const auto& lanes = headVehicle->localRoute()->lanesInIntersection();
            bool conflict = false;
            double offset = room;
            if (pastStopLine(room))
            {
                for (const auto* lane : lanes)
                {
                    const auto area = crossingArea(_vehicle, lane, headVehicle);
                    if (area.end >= 0 && (!blocked || offset + area.begin <= 0))
                    {
                        conflict = true;
                        break;
                    }
                    offset += lane->length();
                }
            }
            if (conflict)
            {
                // 旧現示で進入済みなら停止線を守り、休止だけなら予防減速。
                // Bound travel on a phase change. Sleep alone is only a braking cue.
                if (prohibited)
                    _scene->limitMotion(ownRoom, MotionObservation::Bound::Conflict,
                                        headVehicle->id());
                _scene->addLeader(new VirtualLeader(
                    ownRoom, 0, VirtualLeader::VEHICLE_CLSEC,
                    "Vehicle ID:" + headVehicle->id()));
                isStopped = true;
                break;
            }
        }
        if (clearing)
        {
            const double room = nextInter->nextSection(thatDir)->distanceToNext(
                clSection[i], headVehicle->distance()) - headVehicle->bodyLength() / 2;
            if (!pastStopLine(room)) continue;
        }

        if (_yields(nextInter, thisDir, thatDir, headVehicle))
        {
            /*
             * 相手に道を譲る状況であっても，衝突のおそれがなければ
             * 減速する必要はない
             *
             * Even if the situation to give way to the opponent, there
             * is no need to slow down if there is no risk of collision.
             */

            //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
            // 相手エージェントが走行中の単路
            // A Section on which the opponent agent is traveling
            const Section* collisionSection = nextInter->nextSection(thatDir);

            // 相手が交差点に到達するまでの時間
            // Time until the opponent reaches the intersection
            double thatTti;

            /*
             * 相手が優先車両で，交差点直前で加速中の場合は別処理
             *   動き出したばかりで低速だとthatTtiが過大になるため
             *
             * Another process is needed when the opponent is a priority
             * car and is accelerating just before the intersection
             *   Because thatTti bocomes exessive if it is just starting
             *   to move and the velocity is low.
             */
            if (collisionSection->distanceToNext(
                    clSection[i], headVehicle->distance())
                < headVehicle->bodyLength())
            {
                thatTti = 0.0;
            }
            // 速度がゼロでなければ実際にかかる時間
            // Actual time if the velocity is non-zero
            else if (headVehicle->velocity() > 1.0e-6)
            {
                thatTti = collisionSection->distanceToNext(
                              clSection[i], headVehicle->distance())
                    / headVehicle->velocity();
            }
            // 車が停止している場合は50秒
            // 50 s if the car is pausing
            else
            {
                thatTti = 50.0 * 1000;
            }

            /*
             * thatTtiとthisTtiの差がgap未満なら道を譲る
             *
             * Give way if the difference between thatTti and thisTti
             * is less than gap.
             */
            bool mustYield = thatTti - thisTti < gap;
            if (start.active() && thatTti > 0 && headVehicle->velocity() > 1.e-6
                && headVehicle->localRoute()->turning() == RD::STRAIGHT
                && nextInter->relativeDirection(thisDir, thatDir) == RD::STRAIGHT)
            {
                const double approach = collisionSection->distanceToNext(
                    clSection[i], headVehicle->distance());
                double inside = 0;
                for (const auto* lane : headVehicle->localRoute()->lanesInIntersection())
                {
                    const auto area = crossingArea(
                        _vehicle, lane, headVehicle, true, &start, approach, inside);
                    if (area.projected) mustYield = area.blocked;
                    if (area.blocked) break;
                    inside += lane->length();
                }
            }
            if (queued && headVehicle->localRoute()->turning() == RD::STRAIGHT
                && nextInter->relativeDirection(thisDir, thatDir) == RD::STRAIGHT
                && thatTti < nearLineArrival + gap)
                mustYield = true;
            if (mustYield)
            {
                // 対向直進車に譲る間、停止線を越えた前端の長さを
                // 発進余地に戻さない。車両中心はまだ単路上にある。
                // A turning car may still wait with its nose past the line.
                // Do not count the overhang as fresh space to accelerate.
                const bool yieldingThrough = opposing
                    && headVehicle->localRoute()->turning() == RD::STRAIGHT;
                const VirtualLeader* leader = new VirtualLeader(
                    yieldingThrough ? max(0., ownRoom) : ownRoom,
                    0, VirtualLeader::VEHICLE_CLSEC,
                    "Vehicle ID:" + headVehicle->id());
                _scene->addLeader(leader);
                isStopped = true;
                break;
            }
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 停車中は確率的に休止状態になり，デッドロックを回避する
    // Inactivate stochastically while stopping to avoid deadlock
    if (isStopped && _behavior->velocity() < 1.0e-6
        && _vehicle->randomNumberGenerator()->uniform() < 0.05)
    {
        _decision->setShouldSleep(true);
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_CLSECT");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return isStopped;
}

//======================================================================
bool VehiclePerceiver::_shouldStopByLaneInInter(const Intersection* inter)
{
    // 直進は常にfalse（交差点進入可）
    // False for going straight (The car can enter the intersection)
    if (_localRoute->turning() == RD::STRAIGHT)
    {
        return false;
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_LANEININTER");
#endif //VEHICLE_RECOG_MEASURE_TIME

    bool result = false;

    const Lane* targetLane = _location->nextLane();

    // 交差点の車線に辿り着くまでlocalRouteを読み飛ばす
    // Skip localRoute until reaching a lane in the intersection
    while (!(inter->containsLane(targetLane)))
    {
        targetLane = _localRoute->next(targetLane);
    }

    // 交差点のレーンを処理
    // Processing for lanes in the intersection
    while (inter->containsLane(targetLane))
    {
        // 先行車がいたら進入しない
        // Not enter if there is a preceding car
        if (targetLane->tailAgent())
        {
            const VirtualLeader* leader = new VirtualLeader(
                _location->section()->distanceToNext(
                    _location->lane(), _location->distance())
                    - _body->bodyLength() / 2,
                0, VirtualLeader::LANE_INT, "Lane ID:" + targetLane->id());
            _scene->addLeader(leader);
            result = true;
            break;
        }
        targetLane = _localRoute->next(targetLane);
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_LANEININTER");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return result;
}

//======================================================================
namespace
{
// 停止線までに止まれない場合だけ、最早到達までの出口車両の前進を見込む。
// For a car too close to stop, allow only the space a braking tail will
// release by the earliest front crossing of the stop line.
bool freesExitSpace(const Vehicle* car, const ObjectInLane* tail,
                    double room, double needed)
{
    const auto* moving = dynamic_cast<const Vehicle*>(tail);
    if (!moving || room <= 0 || moving->velocity() < 1.e-6
        || moving->behavior()->sleepDuration() > 0)
        return false;

    const double v = car->velocity(), a = car->body()->maxAcceleration();
    const double b = -car->body()->maxDeceleration();
    const double brake = -moving->body()->maxDeceleration();
    if (v <= 0 || a <= 0 || b <= 0 || brake <= 0 || v * v <= 2 * b * room)
        return false;

    // 最大加速時の移動距離 v*t + a*t*(t+dt)/2 = room を解く。
    // Solve v*t + a*t*(t+dt)/2 = room at maximum acceleration.
    const double dt = AppMates::getTimeManager().unit();
    const double q = v + a * dt / 2;
    const double earliest = 2 * room / (q + sqrt(q * q + 2 * a * room));
    return brakingTravel(moving->velocity(), brake, earliest, dt) >= needed;
}
}

bool VehiclePerceiver::_shouldStopByShortSpace()
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_SHORTSPACE");
#endif //VEHICLE_RECOG_MEASURE_TIME

    // 交差点通過後の最初のレーンで自車長と停止車間を確保する。
    // Reserve our length and standstill gap on the first exit lane.
    const auto* exit = _localRoute->lastLane();
    const auto* tail = exit->tailAgent();
    const double required = _body->bodyLength() + _body->jamDistance();
    const double available = tail ? tail->distance() - tail->bodyLength() / 2 : 0.;
    double room = 0;
    bool result = false;
    if (tail && available < required
        && (tail->velocity() < 1.0e-6 || tail->accel() < 0))
    {
        room = _location->section()->distanceToNext(
            _location->lane(), _location->distance()) - _body->bodyLength() / 2;
        result = exit->length() < required
            || !freesExitSpace(_vehicle, tail, room, required - available);
    }
    if (result)
    {
        const VirtualLeader* leader = new VirtualLeader(
            room, 0, VirtualLeader::VEHICLE_TAIL, "Vehicle ID:" + tail->id());
        _scene->addLeader(leader);

        // 他の車両の進行を妨げないように休止状態になる
        // Inactivate not to disturb the other cars move
        if (_behavior->velocity() < 1.0e-6)
        {
            _decision->setShouldSleep(true);
        }
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_SHORTSPACE");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return result;
}

//======================================================================
bool VehiclePerceiver::_shouldStopByMinHeadway(const Intersection* nextInter)
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_MIN_HEADWAY");
#endif //VEHICLE_RECOG_MEASURE_TIME

    assert(_location->section());

    bool result = false;
    if ((_localRoute->turning() == RD::LEFT
         || _localRoute->turning() == RD::RIGHT)
        && _behavior->velocity() > 1.0e-6
        && AppMates::getTimeManager().time()
                + _location->section()->distanceToNext(
                      _location->lane(),
                      _location->distance())
                    / _behavior->velocity()
                - _location->nextLane()->lastArrivalTime()
            < AppMates::getGVManager().getNumeric("MIN_HEADWAY_AT_TURNING")
                * 1000) // [s]->[ms]
    {
        const VirtualLeader* leader = new VirtualLeader(
            _location->section()->distanceToNext(
                _location->lane(), _location->distance())
                - _body->bodyLength() / 2,
            0, VirtualLeader::TURNING_MIN_HEADWAY,
            "Intersection ID:" + nextInter->id());
        _scene->addLeader(leader);
        result = true;
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_MIN_HEADWAY");
#endif //VEHICLE_RECOG_MEASURE_TIME

    return result;
}

//======================================================================
void VehiclePerceiver::_determineTurningVelocity()
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_BEFORE_TURN");
#endif //VEHICLE_RECOG_MEASURE_TIME

    const auto turn = _localRoute->turning();
    if (turn == RD::RIGHT || turn == RD::LEFT)
    {
        const double distance = _location->section()->distanceToNext(
            _location->lane(), _location->distance());
        _scene->addLeader(new VirtualLeader(
            turnGap(_vehicle, distance), turnSpeed(turn),
            turn == RD::RIGHT ? VirtualLeader::TURNING_RIGHT
                              : VirtualLeader::TURNING_LEFT,
            "Section ID:" + _location->section()->id()));
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_BEFORE_TURN");
#endif //VEHICLE_RECOG_MEASURE_TIME
}

//======================================================================
namespace
{
const Vehicle* mergeHead(const Lane* lane)
{
    const Vehicle* car = lane->headVehicle();
    while (const auto* ev = dynamic_cast<const VehicleEV*>(car))
    {
        if (!ev->isWaiting() && !ev->isChargingInCS()) break;
        car = lane->followingVehicle(car);
    }
    return car;
}
// 進入前は選択済みの直後の交差点内車線を使う。
// Before entry, use only the immediately following, already chosen connector.
const Lane* mergeLane(const Vehicle* car)
{
    const auto* loc = car->location();
    return loc->section() ? loc->nextLane() : loc->lane();
}

double mergeSetback(const Vehicle* car, const Vehicle* other)
{
    const auto* lane = mergeLane(car);
    const auto* rival = mergeLane(other);
    // 合流点からの角の二等分線で車幅を確保する。半角の余接で
    // 両側の前端が同時に進入できなくなる位置を求める。
    // Keep the leading corners apart across the angle bisector. The
    // longitudinal setback is half the larger width times cot(angle/2).
    auto a = lane->directionVector(lane->length());
    auto b = rival->directionVector(rival->length());
    a.normalize();
    b.normalize();
    const double cross = hypot(a.x() - b.x(), a.y() - b.y());
    const double margin = cross > 0
        ? max(car->bodyWidth(), other->bodyWidth()) / 2
              * hypot(a.x() + b.x(), a.y() + b.y()) / cross
        : min(lane->length(), rival->length());
    return min(margin, min(lane->length(), rival->length()));
}

double distanceToMerge(const Vehicle* car)
{
    const auto* loc = car->location();
    const double approach = loc->section() ? loc->nextLane()->length() : 0.;
    return loc->lane()->length() - car->distance() + approach - car->bodyLength() / 2;
}
}

bool VehiclePerceiver::_yieldAtMerge(const Vehicle* other) const
{
    const double own = distanceToMerge(_vehicle);
    const double theirs = distanceToMerge(other);
    const double setback = mergeSetback(_vehicle, other);
    // 進入済みの車を先に通す。両車が手前なら従来の優先規則を使う。
    // Clear an occupied merge first. Otherwise preserve right of way.
    // 制限位置ちょうどでの丸め誤差によって優先を反転させない。
    // A bumper clamped exactly to the setback has not entered the merge.
    if (pastStopLine(min(own, theirs) - setback) && own != theirs) return own > theirs;
    if (other->behavior()->sleepDuration() > 0) return false;
    if (_behavior->sleepDuration() > 0) return true;
    const auto* inter = static_cast<const Intersection*>(mergeLane(_vehicle)->parent());
    const int from = _vehicle->directionFrom();
    const int approach = other->directionFrom();
    const bool us = _yields(inter, from, approach, other);
    const bool them = other->perceiver()->_yields(inter, approach, from, _vehicle);
    if (us != them) return us;
    return own == theirs ? _vehicle->id() > other->id() : own > theirs;
}

//======================================================================
void VehiclePerceiver::_previewMerge(const Intersection* node)
{
    // 共有出口の先頭車だけを比較。予告は速度決定のみに使い、進入順を予約しない。
    // Compare heads sharing an exit. Give a braking cue, never reserve the exit.
    const auto* lane = mergeLane(_vehicle);
    if (!lane || lane->parent() != node || _vehicle->velocity() <= 0) return;
    const bool outside = _location->section() != nullptr;
    const auto* exit = outside ? _localRoute->next(lane) : _location->nextLane();
    if (!exit || exit->previousLanes().size() < 2
        || !dynamic_cast<const Section*>(exit->parent())
        || (outside && (mergeHead(lane) || _localRoute->lanesInIntersection().empty())))
        return;
    const double own = distanceToMerge(_vehicle);
    const double v = _vehicle->velocity(); // m/ms
    const double dt = AppMates::getTimeManager().unit();
    const double brake = -_body->maxDeceleration();
    if (brake <= 0) return;
    // もう1刻み加速しても止まれる間は予告で流出を妨げない。
    // Leave free flow unchanged while another tick of acceleration is affordable.
    const double next = v + _body->maxAcceleration() * dt;
    const double need = next * dt + next * next / (2 * brake);
    if (own - lane->length() > need) return;
    for (const auto* rival : exit->previousLanes())
    {
        if (rival == lane || rival->parent() != node) continue;
        const auto consider = [&](const Vehicle* car) {
            const double setback = mergeSetback(_vehicle, car);
            const double gap = own - setback;
            if (gap <= 0 || gap > need || !_yieldAtMerge(car)) return;
            const double u = car->velocity();
            const double other = distanceToMerge(car);
            if ((other - setback) * v > (own + _body->bodyLength()) * u) return;
            const double rear = other + car->bodyLength(); // [m]
            if (gap * u > rear * v)
            {
                // 合流点を先に抜けても、同じ出口で追いつくときは移動する先行車として扱う。
                // The rival clears first. Preview it as a moving leader only if
                // matching its speed after another tick would use up the gap.
                if (!car->location()->intersection() || v <= u) return;
                const double rearGap = own - rear; // [m]
                const double closing = next - u; // [m/ms]
                // 同速になった時点での現在の希望車頭時間に基づく車間 [m] も確保する。
                // Use the current desired headway for the gap [m] at matched speed.
                const double reserve = _vehicle->determiner()->calcSafetyDistance(
                    u, 0, _scene->desiredHeadway());
                if (rearGap < reserve + closing * (dt + closing / (2 * brake)))
                {
                    _scene->addLeader(new VirtualLeader(
                        rearGap, u, VirtualLeader::VEHICLE_CLINT2, "MergePreview:" + car->id()));
                }
                return;
            }
            _scene->addLeader(new VirtualLeader(
                gap, 0, VirtualLeader::VEHICLE_CLINT2, "MergePreview:" + car->id()));
        };
        const auto* inside = mergeHead(rival);
        if (inside)
        {
            if (outside && inside->location()->nextLane() == exit) consider(inside);
            continue;
        }
        for (const auto* source : rival->previousLanes())
        {
            const auto* car = mergeHead(source);
            if (!car || !car->location()->section() || car->location()->nextLane() != rival
                || car->localRoute()->next(rival) != exit || car->velocity() <= 0
                || car->localRoute()->lanesInIntersection().empty())
                continue;
            const double room = source->length() - car->distance() - car->bodyLength() / 2;
            const int from = rival->beginDirection(), to = rival->endDirection();
            if (from < 0 || to < 0 || !projectsThrough(car, node, from, to, room))
                continue;
            consider(car);
        }
    }
}

//======================================================================
void VehiclePerceiver::_searchPreferentialAgentInIntersection()
{
#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().startClock("VEHICLE_IN_INTER");
#endif //VEHICLE_RECOG_MEASURE_TIME

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 通過予定の交差点内車線を取得する
    // Get the lanes in the intersection to be passed
    const vector<const Lane*>& lanesInInter
        = _localRoute->lanesInIntersection();
    vector<const Lane*> frontLanes;

    /*
     * 前方のレーンを抽出するため，自分自身が登場するまでは読み飛ばし
     *
     * In order to extract the lane ahead, skip until the subject car
     * appears
     */
    unsigned int pos;
    for (pos = 0; pos < lanesInInter.size(); pos++)
    {
        if (lanesInInter[pos] == _location->lane())
        {
            break;
        }
    }
    for (; pos < lanesInInter.size(); pos++)
    {
        frontLanes.push_back(lanesInInter[pos]);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    if (frontLanes.empty())
    {
        // 前方の車線何もなければ何もしない
        // Do nothing if there are no lanes ahead
    }
    else
    {
        // 交錯車線を取得する
        // Get collision lanes
        vector<const Lane*> clInter;
        vector<const Lane*> clSection;
        _location->intersection()->getCollisionLanes(
            frontLanes, clInter, clSection);

        int thisDir = _location->intersection()->direction(
            _location->prevIntersection());

        // 交錯点一覧に端点の共有が含まれなくても出口を照合する。
        // A shared endpoint need not appear in the geometric crossing list.
        const Lane* exit = _location->nextLane();
        const bool merging = exit && exit->previousLanes().size() > 1
            && dynamic_cast<const Section*>(exit->parent())
            && mergeHead(_location->lane()) == _vehicle;
        if (merging)
        {
            _previewMerge(_location->intersection());
            // 全流入路で同じ順序で先頭車を選ぶ。三すくみを避ける。
            // Elect one leader in a common lane order, even for cyclic priorities.
            const Vehicle* first = nullptr;
            double setback = 0;
            for (const auto* incoming : exit->previousLanes())
            {
                if (incoming->parent() != _location->intersection()) continue;
                const auto* car = mergeHead(incoming);
                if (!car || car->location()->nextLane() != exit) continue;
                if (car != _vehicle)
                    setback = max(setback, mergeSetback(_vehicle, car));
                if (!first || first->perceiver()->_yieldAtMerge(car))
                    first = car;
            }
            if (first && first != _vehicle)
            {
                const double limit = max(0., distanceToMerge(_vehicle) - setback);
                _scene->limitMotion(limit, MotionObservation::Bound::Merge, first->id());
                _scene->addLeader(new VirtualLeader(
                    limit, 0, VirtualLeader::VEHICLE_CLINT2, "Merge:" + first->id()));
            }
        }

        for (auto itr : clInter)
        {
            const Vehicle* clTail = itr->tailVehicle();
            for (const Vehicle* clVehicle = clTail;
                 clVehicle != nullptr;
                 clVehicle = itr->frontVehicle(clVehicle))
            {
                // 簡易検索の場合は最後尾エージェントのみ
                // For simple search, search only the last agent
                if (!_checksCollisionStrictly && clVehicle != clTail)
                {
                    break;
                }
                // 自分自身は無視する
                // Ignore the subject vehicle itself
                if (clVehicle == _vehicle)
                {
                    continue;
                }
                int thatDir = clVehicle->directionFrom();

                if (_yields(
                        _location->intersection(), thisDir, thatDir, clVehicle))
                {
                    /*
                     * 車線同士の交点の位置を計算
                     *
                     * Calculate the position of intersections point
                     * between lanes
                     */
                    const Lane*                lookupLane = nullptr;
                    const vector<const Lane*>& thatLanes
                        = clVehicle->localRoute()->lanesInIntersection();
                    auto itr_l = find(thatLanes.begin(), thatLanes.end(), itr);
                    if (itr_l == thatLanes.end())
                    {
                        break;
                    }

                    // 交点を持つ自分側の車線
                    // Own lane with intersection point
                    const Lane* thisClLane = nullptr;
                    // 自分側の交点までの距離
                    // Own distance to intersection point
                    double thisClDistance = 0.0;

                    // 交点を持つ相手側の車線
                    // Opponent's lane with intersection point
                    const Lane* thatClLane = nullptr;
                    // 相手側の交点までの距離
                    // Opponent's distance to intersection point
                    double thatClDistance = 0.0;

                    for (; itr_l != thatLanes.end(); itr_l++)
                    {
                        for (lookupLane = _location->lane();
                             _location->intersection()->containsLane(
                                 lookupLane);
                             lookupLane = _localRoute->next(lookupLane))
                        {
                            AmuPoint cp;
                            if (lookupLane->createIntersectionPoint(
                                    (*itr_l)->lineSegment(), &cp))
                            {
                                // 交点が見つかった
                                // Intersection point found
                                thisClLane     = lookupLane;
                                thisClDistance = thisClLane->lineSegment()
                                                     ->pointBegin()
                                                     .distance(cp);

                                thatClLane     = (*itr_l);
                                thatClDistance = thatClLane->lineSegment()
                                                     ->pointBegin()
                                                     .distance(cp);
                            }
                            if (thisClLane)
                            {
                                break;
                            }
                        }
                        if (thatClLane)
                        {
                            break;
                        }
                    }

                    // 交錯車線なし
                    // No collision lanes
                    if (!thisClLane || !thatClLane)
                    {
                        continue;
                    }
                    // 共有する終点の優先判定は上で一度だけ行う。
                    // Do not yield a second time at the shared endpoint.
                    if (merging && thisClLane == _location->lane() && thatClLane == itr
                        && clVehicle == mergeHead(itr) && clVehicle->location()->nextLane() == exit
                        && abs(thisClDistance - thisClLane->length()) < 1e-6
                        && abs(thatClDistance - thatClLane->length()) < 1e-6)
                        continue;

                    /*
                     * 自分と相手のどちらかがすでに交錯点を通過
                     *
                     * The subject or the opponent car has already
                     * passed the collision point
                     */
                    if ((thisClLane == _location->lane()
                         && thisClDistance
                             < _location->distance() + _body->bodyLength() / 2)
                        || (thatClLane == clVehicle->location()->lane()
                            && thatClDistance < clVehicle->distance()
                                    + clVehicle->bodyLength() / 2))
                    {
                        continue;
                    }

                    /*
                     * thisClLaneから上流に遡りながら，停止すべき点
                     * までの距離を算出
                     *
                     * Calculate the distance to the point to stop
                     * with going upstream from thisClLane
                     */
                    double distanceToStop = thisClDistance;
                    while (lookupLane != _location->lane())
                    {
                        lookupLane = _localRoute->previous(lookupLane);
                        assert(_location->intersection()->containsLane(
                            lookupLane));
                        distanceToStop += lookupLane->length();
                    }
                    distanceToStop -= _location->distance();

                    const VirtualLeader* leader = new VirtualLeader(
                        distanceToStop - _body->bodyLength() / 2, 0,
                        VirtualLeader::VEHICLE_CLINT2,
                        "Vehicle ID:" + clVehicle->id());
                    _scene->addLeader(leader);
                }
            }
        }
    }

#ifdef VEHICLE_RECOG_MEASURE_TIME
    ClockerManager::instance().stopClock("VEHICLE_IN_INTER");
#endif //VEHICLE_RECOG_MEASURE_TIME
}

//======================================================================
bool VehiclePerceiver::_canWatch(const Vehicle* other) const
{
    assert(other);

    /*
     * 一般の交通流シミュレータは他者を正しく認知できるため，この関数は
     * 常にtrueを返す．必要に応じて書き換える．
     *
     * This function always returns true because cars in general traffic
     * simulators can recognize others correctly. Rewrite if necessary.
     */
    return true;
}

//======================================================================
bool VehiclePerceiver::_yields(
    const Intersection* inter, int thisDir, int thatDir, const Vehicle* other) const
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 交差点での車両の相互作用を無視するフラグ
    // Flag to ignore car interactions at intersection
    if (AppMates::getGVManager().getFlag("DEBUG_FLAG_IGNORE_YIELDING"))
    {
        return false;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    const auto thisPermission
        = inter->permission(thisDir, _localRoute->turning(), _vehicle);
    const auto thatPermission
        = inter->permission(thatDir, other->localRoute()->turning(), nullptr);

    AmuPoint crossPoint;

    /*
     * 交錯を厳密に評価する場合，交錯点上に車両がいたら他車が道を譲る
     *
     * When evaluating collisions strictly, if a car is on the collision
     * point, other car gives way.
     */
    if (_checksCollisionStrictly
        && _location->lane()->createIntersectionPoint(
            other->location()->lane()->lineSegment(), &crossPoint))
    {
        AmuPoint thisPoint = _location->position();
        AmuPoint thatPoint = other->location()->position();
        double   thisDistance
            = crossPoint.distance(thisPoint) - _body->bodyLength() / 2;
        double thatDistance
            = crossPoint.distance(thatPoint) - other->bodyLength() / 2;
        if (thisDistance < 0 || thatDistance < 0)
        {
            if (thisDistance > thatDistance)
            {
                return true;
            }
            else
            {
                return false;
            }
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // スリープ状態の自動車には道を譲らない
    // Not give way to  an inactive car
    if (other->behavior()->sleepDuration() > 0)
    {
        return false;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 交差点内での進路が交わらない場合は道を譲らない
    // Not give way if the paths in the intersection do not intersect
    bool                       hasCrossPoint = false;
    const vector<const Lane*>& thisLanes = _localRoute->lanesInIntersection();
    const vector<const Lane*>& thatLanes
        = other->localRoute()->lanesInIntersection();
    for (unsigned int i = 0; i < thisLanes.size(); i++)
    {
        for (unsigned int j = 0; j < thatLanes.size(); j++)
        {
            if (thisLanes[i]->createIntersectionPoint(
                    thatLanes[j]->lineSegment(), &crossPoint))
            {
                hasCrossPoint = true;
                break;
            }
        }
        if (hasCrossPoint)
        {
            break;
        }
    }
    if (!hasCrossPoint)
    {
        return false;
    }

    /**
     * @todo これ以降は進路が交わることが前提であるので，単純化できる
     */

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 赤点滅信号の優先順位は最下位
    // Flashing-red lights have the lowest priority

    /*
         * 自分が赤点滅以外で，相手が赤点滅の場合
         *
         * In the case other than flashing-red light for the subject car
         * and flashing-red light for the opponent.
         */
    if (thisPermission != Signal::Permission::PAUSING
        && thatPermission == Signal::Permission::PAUSING)
    {
        return false;
    }
    /*
         * 自分が赤点滅で，相手が赤点滅以外の場合
         *
         * In the case flashing-red light for the subject car
         * and other than flashing-red light for the opponent
         */
    if (thisPermission == Signal::Permission::PAUSING
        && thatPermission != Signal::Permission::PAUSING)
    {
        return true;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 自分と相手が同方向から進入しようとする場合は別処理
     *   一般的なケースではないが，道路中央から右左折する路面電車と
     *   直進する自動車の関係などとしてあり得る．
     *
     * Separate processing if the subject and the opponent car try to
     * enter from the same direction
     *   Although it is an unusual case, there may be a relationship
     *   between a tram turning from the center of the roadway and
     *   a car going straight.
     */
    /**
     * @todo 処理が長いため分離を検討
     */
    if (thisDir == thatDir)
    {
        // 直進車優先
        // A car going straight has the highest priority
        if (_localRoute->turning() == RD::STRAIGHT)
        {
            return false;
        }
        // 左折車は第2位
        // A car turning left has the second priority
        else if (_localRoute->turning() == RD::LEFT)
        {
            if (other->blinker()->direction() == Blinker::NONE)
            {
                /*
                 * 自分と相手を結ぶベクトルを作成し，自分の進行方向と
                 * なす角を求める．負なら相手が左にいるため道を譲る．
                 *
                 * Create a vector that connects from the subject car
                 * and the opponent, and find the angle that makes with
                 * the direction of movement of the subject car. If the
                 * negative angle means that the opponent car is on the
                 * left, so the subject car gives way.
                 */
                /**
                 * @todo 符号正しいか要確認、LocalRouteを用いた判定が必要か
                 */
                AmuVector posVector(
                    _location->position(), other->location()->position());
                if (_vehicle->directionVector().calcAngle(posVector) < 0)
                {
                    return true;
                }
            }
            return false;
        }
        // 右折車は第3位
        // A car turning right has the third priority
        else if (_localRoute->turning() == RD::RIGHT)
        {
            if (other->blinker()->direction() == Blinker::NONE
                || other->blinker()->direction() == Blinker::LEFT)
            {
                /*
                 * 自分と相手を結ぶベクトルを作成し，自分の進行方向と
                 * なす角を求める
                 *
                 * Create a vector that connects from the subject car
                 * and the opponent, and find the angle that makes with
                 * the direction of movement of the subject car. If the
                 * positive angle means that the opponent car is on the
                 * right, so the subject car gives way.
                 */
                /**
                 * @todo 符号正しいか要確認、LocalRouteを用いた判定が必要か
                 */
                AmuVector posVector(
                    _location->position(), other->location()->position());
                if (_vehicle->directionVector().calcAngle(posVector) > 0)
                {
                    return true;
                }
            }
            return false;
        }
        // その他？
        // Other cases?
        else
        {
            return true;
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 一般的な優先順位の判定
    // Usual priority determination
    /**
     * @todo 処理が長いため分離を検討
     */
    else
    {
        /*
         * 右折車は直進車・左折車に道を譲る [cf. 道交法第三十七条]
         *
         * A car turning right gives way to cars going straight and
         * turning left
         */
        if (_localRoute->turning() == RD::RIGHT)
        {
            /*
             * 自分：右折，相手：直進
             *
             * The subject car  : turning right,
             * the opponent car : going straight
             */
            if (other->blinker()->direction() == Blinker::NONE)
            {
                return true;
            }
            /*
             * 自分：右折，相手：左折
             *
             * The subject car  : turning right,
             * the opponent car : turning left
             */
            else if (other->blinker()->direction() == Blinker::LEFT)
            {
                if (((inter->relativeDirection(thisDir, thatDir))
                     == (RD::RIGHT | RD::LEFT)))
                {
                    /*
                     * 相手が右あるいは左から交差点に進入する場合は
                     * 交錯は生じない
                     *
                     * If the opponent car is entering the intersection
                     * from the right or left, collisions do not occur.
                     */
                    return false;
                }
                else
                {
                    return true;
                }
            }
            /*
             * 自分：右折，相手：右折
             *
             * The subject car  : turning right,
             * the opponent car : turning right
             */
            else if (other->blinker()->direction() == Blinker::RIGHT)
            {
                /*
                 * 交差点に左方から進入する車両を優先する
                 *
                 * Give priority to the car entering the intersection
                 * from the left.
                 */
                if (inter->relativeDirection(thisDir, thatDir) == RD::LEFT)
                {
                    return true;
                }
                else
                {
                    return false;
                }
            }
            return true;
        }

        /*
         * 道幅の広い道路を走行する車両優先 [cf. 道交法第三十六条２]
         * Give priority to cars which are going on wide roadway
         */
        /**
         * @todo 本来は道路幅を厳密に定義すべき
         */
        else if (
            inter->numIn(thisDir) + inter->numOut(thisDir)
            > inter->numIn(thatDir) + inter->numOut(thatDir) + 4)
        {
            return false;
        }
        else if (
            inter->numIn(thisDir) + inter->numOut(thisDir) + 4
            < inter->numIn(thatDir) + inter->numOut(thatDir))
        {
            return true;
        }

        /*
         * 交差点に左方から進入し直進する車両を優先
         * [cf. 道交法第三十六条１]
         * 注）法的には「左方から進行する車両」を優先するとあるが，
         *     「左方から直進する」と替えることで，左方から左折する
         *     車両より直進する車両を優先させることとした
         *
         * Give priority to cars entering the intersection from
         * the left and going straight.
         */
        else if (inter->relativeDirection(thisDir, thatDir) == RD::LEFT)
        {
            /*
             * 自分：直進 or 左折，相手：左から直進
             *
             * The subject car  : going straight or turning right,
             * the opponent car : going straight from the left
             */
            if (other->blinker()->direction() == Blinker::NONE
                && _localRoute->turning() != RD::LEFT)
            {
                return true;
            }
            /*
             * 自分：直進 or 左折，相手：左から右左折
             *
             * The subject car  : going straight or turning right,
             * the opponent car : turning left or right from the left
             */
            else
            {
                return false;
            }
        }
        /*
         * それ以外の場合は直進車優先
         * Give priority to cars going straight in other cases
         */
        else
        {
            if (other->blinker()->direction() == Blinker::NONE
                && _localRoute->turning() != RD::STRAIGHT)
            {
                return true;
            }
            else
            {
                return false;
            }
        }
    }
}

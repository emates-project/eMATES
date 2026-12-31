/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleActor.cpp
 */
#include "VehicleActor.hpp"
#include "AppMates.hpp"
#include "Blinker.hpp"
#include "CustomMessage.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LinkFlowMonitor.hpp"
#include "LinkFlowRecord.hpp"
#include "LocalLaneRouter.hpp"
#include "RandomNumberGenerator.hpp"
#include "RoadMap.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "TrafficCounterComponent.hpp"
#include "Vehicle.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVActor.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleGlobalRoute.hpp"
#include "VehicleLocalRoute.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#include "io/LinkFlowMonitorWriter.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "ped/VehiclePedExt.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <cassert>
#include <cstdlib>
#ifdef _OPENMP
#include <omp.h>
#endif

using namespace std;

#define PAUSE_VELOCITY_THRESHOLD 1.0e-4
#define PAUSE_DURATION_THRESHOLD 1000

//======================================================================
void VehicleActor::setVehicle(
    Vehicle* vehicle, VehicleBehavior* behavior, VehicleBodyProperty* body,
    VehicleDecision* decision, VehicleGlobalRoute* globalRoute,
    VehicleLocalRoute* localRoute, VehicleLocation* location,
    VehicleScene* scene, LocalLaneRouter* localRouter, Blinker* blinker)
{
    _vehicle     = vehicle;
    _behavior    = behavior;
    _body        = body;
    _decision    = decision;
    _globalRoute = globalRoute;
    _localRoute  = localRoute;
    _location    = location;
    _scene       = scene;
    _localRouter = localRouter;
    _blinker     = blinker;

    _requiresReroute      = false;
    _requiresLocalReroute = false;
}

//======================================================================
void VehicleActor::_beginMotionStep()
{
    _crossedLane = nullptr;
    _passedCounters.clear();
    _periodicReasons = 0;
    _localReroutes = 0;
    _location->setOldDistance(_location->distance());
}

void VehicleActor::act()
{
    _beginMotionStep();
    _driveStep();
}

//======================================================================
void VehicleActor::_driveStep()
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 加速度および速度の更新
    // Update acceleration and velocity
    _behavior->setAccel(_decision->decidedAccel());
    _renewVelocity();

    // 速度履歴の保存
    // Record velocity history
    if (AppMates::getGVManager().getFlag("VEHICLE_VELOCITY_HISTORY_RECORD")
        && (AppMates::getTimeManager().step() - _location->startingStep())
                % (int)AppMates::getGVManager().getNumeric(
                    "VEHICLE_VELOCITY_HISTORY_INTERVAL")
            == 0)
    {
        _renewVelocityHistory();
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 休止状態タイマのカウントダウン
    // Countdown timer for inactive state
    if (_behavior->sleepDuration() > 0)
    {
        _behavior->addSleepDuration(-AppMates::getTimeManager().unit());
    }
    // 休止状態の開始
    // Start inactive state
    else if (_decision->shouldSleep())
    {
        // 停車中に予約しても、同じ刻みに発進したら次も知覚する。
        // If the car launched this tick, do not reuse its acceleration
        // without observing traffic on the next tick.
        if (_behavior->velocity() == 0)
        {
            _behavior->setSleepDuration(1500);
        }
        _decision->setShouldSleep(false);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 距離の更新
    // Update distance
    /**
     * @todo 2次精度にする
     */
    const double gain = _vehicle->velocity() * AppMates::getTimeManager().unit();
    if ((_vehicle->strictRouting() || _localRouter->missedTurnExit()) && !_canAdvance(gain))
    {
        return;
    }
#ifdef _OPENMP
    // 複数のレーン束にまたがる通過記録と経路更新を他車の行動と混在させない。
    // A second crossing can write a different bundle's flow records and
    // require a route update. Finish those rare steps after parallel actions.
    const auto* next = _location->nextLane();
    const double remaining = _location->distance() + gain - _location->lane()->length();
    if (remaining >= 0 && next && remaining >= next->length() && omp_in_parallel())
    {
        const_cast<RoadMap*>(_location->roadMap())->queueMotion(this);
        return;
    }
#endif
    finishMotion();
}

//======================================================================
void VehicleActor::finishMotion()
{
    const double gain = _vehicle->velocity() * AppMates::getTimeManager().unit();
    _location->addDistance(gain);
    _location->addDistanceFromInflowBorder(gain);
    _location->addTripLength(gain);

    while (true)
    {
        const auto* fromSection = _location->section();
        const bool enterCS = _updateLane();
        if (_vehicle->routingFailed()) return;
        if (!_crossedLane) break;

        auto* lane = const_cast<Lane*>(_location->lane());
        lane->setLastArrivalTime(AppMates::getTimeManager().time());
        const bool arrived = fromSection && _location->intersection()
            && _vehicle->endsRoadLegAt(_location->intersection());
        if (enterCS || arrived || _location->distance() < lane->length())
        {
            lane->registerAgentToAdd(_vehicle);
            break;
        }

        // 単路進入などで次のレーンが未決定なら、残距離の消費前に入口で探索。
        // A new section normally waits for postact. Resolve it at the
        // entrance before spending the remaining distance in this step.
        if (_location->section() && (_requiresLocalReroute || _requiresReroute))
        {
            const double carried = _location->distance();
            _location->setDistance(0);
            _applyReroutes();
            if (_vehicle->routingFailed()) return;
            _location->setDistance(carried);
        }
        if (!_location->nextLane() || _location->nextLane() == lane
            || !(_location->distance() - lane->length() < _location->distance()))
        {
            // 不正な車線列で無限に進めないようにする。
            // Do not loop forever on a broken chain or a non-progressing length.
            cerr << "ERROR: cannot traverse lane " << lane->id() << " in "
                 << lane->parent()->id() << " for vehicle " << _vehicle->id() << endl;
            exit(EXIT_FAILURE);
        }
        if ((_vehicle->strictRouting() || _localRouter->missedTurnExit()) && !_canAdvance(0)) return;
    }

#ifdef INCLUDE_PEDESTRIANS
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 上流で停止できず進入してしまう予定の横断歩道レーンへの登録
     *
     * Registration to the crosswalk lane that this vehicle will enter
     * without being able to stop upstream.
     */
    if (_vehicle->pedExt()->requiresNotification())
    {
        _vehicle->pedExt()->notifyCrosswalkLane();
    }
#endif //INCLUDE_PEDESTRIANS

    _requestPeriodicLocalReroute();
}

//======================================================================
// 一度に境界一つ。構内に入ったときは残距離で通過させない。
// Process at most one boundary. Station admission ends this road movement.
bool VehicleActor::_updateLane()
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // レーンへの登録
    // Registration to lane
    if (_location->distance() < _location->lane()->length())
    {
        //--------------------------------------------------------------
        /*
         * 車両がレーンの終点に達していない場合は同一レーンに登録する
         *
         * Register in the same lane if the car has not reached the end
         * of the lane.
         */
        const_cast<Lane*>(_location->lane())->putAgent(_vehicle);

        /*
         * 加えて，車両が単路部にいる場合で，次の交差点まで50m以内で，
         * 次に右左折するときはウィンカーを点ける
         *
         * Additionally, turn on the blinker if the car is on a section,
         * is within 50m to the next intersection, and will turn left or
         * right.
         */
        if (_location->section())
        {
            if (_location->section()->distanceToNext(
                    _location->lane(), _location->distance())
                    <= 50
                && (_localRoute->turning().value() != _blinker->direction()))
            {
                if (_localRoute->turning() == RD::LEFT)
                {
                    _blinker->setLeft();
                }
                else if (_localRoute->turning() == RD::RIGHT)
                {
                    _blinker->setRight();
                }
                else
                {
                    _blinker->setNone();
                }
            }
        }

    }
    else
    {
        //--------------------------------------------------------------
        // 次の車線に移る
        // Move to next lane
        const auto* lane = _location->lane();
        const double start = _crossedLane ? 0 : _location->oldDistance();
        lane->counters(&_passedCounters, start, lane->length());
        if (!_crossedLane) _crossedLane = lane;
        _location->addDistance(-lane->length());

        // VehicleLocationの_lane, _intersection, _sectionの更新
        // Update _lane, _intersection, _section of VehicleLocation
        if (!_location->section())
        {
            assert(_location->intersection());

            // 単路部内の停止回数をクリア
            // Clear the number of pausing in section
            _behavior->setNumPausing(0);

            if (_location->intersection()->containsLane(_location->nextLane()))
            {
                // 交差点内の次の車線へ
                // To the next lane in the intersection
                _runIntersection2Intersection();
            }
            else
            {
                // 交差点から単路部へ
                // From intersection to section
                _runIntersection2Section();
                if (_blinker->direction() != Blinker::NONE)
                {
                    _blinker->setNone();
                }
            }
        }
        else
        {
            if (_location->section()->containsLane(_location->nextLane()))
            {
                // 単路部内の次の車線へ
                // To the next lane in the section
                _runSection2Section();
            }
            else
            {
                // 単路部から交差点へ
                // From section to intersection
                return _runSection2Intersection();
            }
        }
    }
    return false;
}

//======================================================================
void VehicleActor::_requestPeriodicLocalReroute()
{
    if (!_location->section() || _decision->isLaneChangeExecutable()
        || _decision->isLaneChangeActive())
    {
        return;
    }
    // 従来の通常車の時刻判定を両車種で使う。時刻は ms。
    // Preserve the regular vehicle clocks [ms]. The elapsed tick applies
    // only while remaining on a lane. Events and both clocks share one flag.
    const auto now = AppMates::getTimeManager().time();
    const auto start = _location->startingTime();
    if (!_crossedLane && now > start && (now - start) % 5000 == 0)
    {
        _periodicReasons |= SinceInsertion;
    }
    if (now % 10000 == 0)
    {
        _periodicReasons |= SimulationClock;
    }
    if (_periodicReasons)
    {
        _requiresLocalReroute = true;
    }

    // 先読み方式によらず、隣接車線が使えるようになった時点で
    // 未解決の進路を再探索する。通常の車線変更の安全判定は維持する。
    // In either lookahead mode, retry an unresolved route when an adjacent
    // lane becomes available. The usual lane-change safety checks still apply.
    if (!_crossedLane && !_requiresLocalReroute
        && _localRouter->routeMatch(LanePosition::Center) != LocalLaneRouter::RouteMatch::Reached
        && _localRoute->targetDirection() == LanePosition::Center
        && _location->distance() > _location->oldDistance())
    {
        const auto* lane = _location->lane();
        for (auto side : {LanePosition::Left, LanePosition::Right})
        {
            const auto* adjacent = lane->sideLane(side, _location->distance());
            if (adjacent && adjacent != lane->sideLane(side, _location->oldDistance()))
            {
                _requiresLocalReroute = true;
                break;
            }
        }
    }
}

//======================================================================
void VehicleActor::_renewVelocity()
{
    double velocity = _behavior->velocity()
        + _behavior->accel() * AppMates::getTimeManager().unit();
    auto* motion = _scene->motion();
    // 変更開始時の認知は元の車線で行われた。新しい進路を認知する前に
    // 境界を越えない。通常車とEVで同じ速度を距離・電力量に使う。
    // A change starts after perception. Do not cross the boundary before
    // the new turn has been perceived. Use the same speed for motion and work.
    if (_location->section() && _requiresLocalReroute && !_location->nextLane()
        && _location->distance() + velocity * AppMates::getTimeManager().unit()
               >= _location->lane()->length())
    {
        if (motion) motion->boundary = true;
        velocity = 0.0;
    }
    // 通常の制動で移動余地を超える場合、履歴・距離・仕事の計上前に制限。
    // Last resort when ordinary braking cannot fit this tick's travel.
    // Apply once, before velocity history, distance, detectors and EV work.
    const double dt = AppMates::getTimeManager().unit();
    const double room = max(0., _scene->frontClearance());
    const bool limited = velocity * dt > room;
    if (limited)
    {
        velocity = room / dt;
        ++_clearanceStops;
    }
    if (velocity < 1.0e-6)
    {
        velocity = 0.0;
        _behavior->setAccel(0.0);

        /*
         * 交差点内部での停車はデッドロックの要因となるため，確率的に
         * 休止状態にする
         *
         * Stopping inside an intersection can cause deadlock, so the
         * car stochastically becomes an inactive state 
         */
        if (_location->intersection()
            && _vehicle->randomNumberGenerator()->uniform() < 0.1)
        {
            _behavior->setSleepDuration(1500);
        }
    }
    if (limited)
    {
        _behavior->setAccel((velocity - _behavior->velocity()) / dt);
    }
    if (motion)
    {
        motion->lane = _location->lane();
        motion->turn = _localRoute->turning().value();
        motion->position = _location->distance();
        motion->speed = _behavior->velocity();
        motion->requested = _decision->decidedAccel();
        motion->applied = velocity;
        motion->limited = limited;
    }
    _behavior->setVelocity(velocity);

    // 一旦停止と判定された場合の処理
    // Processing when being judged pausing
    if (velocity < PAUSE_VELOCITY_THRESHOLD)
    {
        if (!_behavior->isPausing())
        {
            _behavior->setIsPausing(true);
            _behavior->setPauseStartTime(AppMates::getTimeManager().time());
        }
        _pause();
    }
    else
    {
        if (_behavior->isPausing())
        {
            _behavior->setIsPausing(false);
            _behavior->clearPauseStartTime();
        }
    }
}

//======================================================================
void VehicleActor::_renewVelocityHistory()
{
    _behavior->addVelocityRateHistory(_behavior->velocity() / _scene->vMax());
}

//======================================================================
void VehicleActor::_runIntersection2Intersection()
{
    _resetPauseState();

    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());
    const auto* next = _localRoute->next(_location->lane());
    _location->setNextLane(next ? next : _location->lane()->nextStraightLane());
}

//======================================================================
bool VehicleActor::_canAdvance(double gain)
{
    if (_location->distance() + gain < _location->lane()->length()) return true;
    // 変更を開始できなかったときだけ、終端に直結する進路を確定前に検査。
    // A newly started shift clears nextLane until the connector is rebuilt.
    // Never commit a forbidden exit or an unintended terminal after deferral.
    const auto* turn = _localRouter->missedTurnExit();
    if (turn && _location->section() && _location->nextLane()
        && !_location->section()->containsLane(_location->nextLane()))
    {
        const auto* from = _location->prevIntersection();
        const auto* via = _location->section()->nextIntersection(_location->lane());
        const auto* out = via->nextSection(turn);
        // Keep hard restrictions fatal, even when detected before entry.
        const auto* restriction = out ? out->entryRestriction(from, via, *_body->type()) : nullptr;
        if (restriction)
        {
            const auto* ev = dynamic_cast<const VehicleEV*>(_vehicle);
            if (ev && ev->targetCS())
                VehicleEVActor::reportChargingFailure(ev, restriction, out, false);
            _vehicle->stopRouting(from, via, turn, restriction);
            return false;
        }
        if (_vehicle->isUnintendedTerminal(turn) || !out || !via->hasValidPath(from, turn))
        {
            _vehicle->failMandatoryTurn(from, via, turn);
            return false;
        }
    }
    return !_vehicle->strictRouting() || !_location->intersection()
        || _location->intersection()->containsLane(_location->nextLane())
        || _canLeaveIntersection();
}

//======================================================================
bool VehicleActor::_canLeaveIntersection()
{
    const auto* via = _location->intersection();
    const auto* from = _location->prevIntersection();
    const auto* outgoing = via->nextSection(_location->lane());
    if (!outgoing)
    {
        _vehicle->stopRouting(from, via, nullptr, "no_legal_candidate");
        return false;
    }
    if (const char* reason = outgoing->entryRestriction(from, via, *_body->type()))
    {
        _vehicle->stopRouting(from, via, outgoing->anotherIntersection(via), reason);
        return false;
    }
    return true;
}

//======================================================================
void VehicleActor::_runIntersection2Section(ExitKind kind)
{
    _resetPauseState();

    _location->setSection(
        _location->intersection()->nextSection(_location->lane()));

    // 交差点に通過時間を通知
    // Notify passing time to intersection
    int from
        = _location->intersection()->direction(_location->prevIntersection());
    int to = _location->intersection()->direction(_location->section());
    assert(0 <= from && from < _location->intersection()->numNexts());
    assert(0 <= to && to < _location->intersection()->numNexts());

    if (auto* observation = _vehicle->routeObservation())
    {
        observation->enteredSection(
            _location->prevIntersection(), _location->intersection(),
            _location->section(), *_body->type());
    }

    // 充電後の出庫は新しい単路の起点。構内時間を通過標本に含めない。
    // A station departure starts a new section without a through movement.
    if (kind == ExitKind::THROUGH)
    {
        _location->intersection()
            ->linkFlowRecord(from)
            ->recordOutflowFromIntersection(_vehicle, to);
    }
    _location->beginSection(AppMates::getTimeManager().time());

    // Intersection::_watchedVehiclesのリセット
    // Reset Intersection::_watchedVehicles
    if (_behavior->isNotifying())
    {
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
        const_cast<Intersection*>(_location->intersection())
            ->eraseWatchedVehicle(_vehicle);
        /*
        const_cast<Section*>(_location->section())
        ->addWatchedVehicle(_vehicle);
        */
    }

    _finishIntersectionExit();
}

//======================================================================
bool VehicleActor::_deviatedOnExit() const
{
    const auto* via = _location->intersection();
    const auto* next = _location->section()->anotherIntersection(via);
    if (!_location->prevIntersection() || _vehicle->routingFailed()
        || _vehicle->endsRoadLegAt(next))
    {
        return false;
    }
    // 同じ単路を後でも通る場合がある。今回通過した位置だけを照合する。
    // A later occurrence of the same link does not validate this exit.
    const int pos = _globalRoute->lastPassedIntersectionIndex();
    const auto& path = _globalRoute->route().intersections();
    return pos < 0 || static_cast<size_t>(pos) + 1 >= path.size()
        || path[pos] != via || path[pos + 1] != next;
}

//======================================================================
void VehicleActor::_finishIntersectionExit()
{
    // 充電計画を確定済みならその経路を照合する。要求は postact で一度だけ処理。
    // Check the final path, including any newly committed charging plan.
    // Coalesce requests for this exit into a single search in postact.
    if (_deviatedOnExit())
    {
        _requiresReroute = true;
        if (AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
        {
            const auto* via = _location->intersection();
            const auto* next = _location->section()->anotherIntersection(via);
            cout << "vehicle: " << _vehicle->id()
                 << ", rerouting after passing intersection: " << via->id()
                 << ", next: " << next->id() << endl;
        }
    }

    _location->setPrevIntersection(_location->intersection());
    _location->setIntersection(nullptr);

    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());
    if (_vehicle->laneTrace()) _vehicle->traceSectionEntry();

    // postact() 内で localReroute する
    // localReroute in postact()
    _requiresLocalReroute = true;
}

//======================================================================
void VehicleActor::_runSection2Section()
{
    _resetPauseState();
    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());

    const Lane* nextLaneCandidate
        = _localRouter->nextLaneWithoutLaneChange(_location->lane());
    if (nextLaneCandidate)
    {
        _location->setNextLane(nextLaneCandidate);
    }
    else
    {
        // postact() 内でlocalRerouteおよびdecideNextLaneする
        // localReroute and decideNextLane in postact()
        _requiresLocalReroute = true;
    }
}

//======================================================================
bool VehicleActor::_runSection2Intersection()
{
    _location->setDistanceFromInflowBorder(0);
    _location->setIntersection(
        _location->section()->nextIntersection(_location->lane()));

    /*
     * 車線変更を行いながら交差点に進入する場合は強制終了
     *
     * In the case of entering an intersection while lane-changing,
     * forced to terminate it.
     */
    if (_decision->isLaneChangeActive())
    {
        if (AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
        {
            cerr << "vehicle:" << _vehicle->id()
                 << " enters intersection while lane changing"
                 << " from section:" << _location->section()->id() << endl;
        }
        const_cast<VehicleLaneChangeActor*>(_vehicle->laneChangeActor())
            ->abortLaneChange();
    }

    // リンク旅行時間の記録
    // Record link travel time
    bool isUp = _location->section()->isUp(_location->lane());
    _location->section()->linkFlowRecord(isUp)->recordOutflowFromSection(
        _vehicle);

    if (_location->section()->linkFlowMonitor(isUp))
    {
        _location->section()->linkFlowMonitor(isUp)->recordPassedVehicle(
            _vehicle);
    }

    _resetPauseState();

    // 最後に通過した交差点を登録
    // Register the last passed intersection
    if (!(_location->prevIntersection()))
    {
        _globalRoute->setLastPassedIntersectionIndex(_location->intersection());
    }
    else
    {
        _globalRoute->setLastPassedIntersectionIndex(
            _location->prevIntersection(), _location->intersection());
    }

    // Section::_watchedVehicles のリセット
    // Reset Section::_watchedVehicles
    if (_behavior->isNotifying())
    {
        const_cast<Section*>(_location->section())
            ->eraseWatchedVehicle(_vehicle);
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
    }

    _location->setSection(nullptr);

    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());
    _requiresLocalReroute = true;

    // 通過する急速CSを含め、走行を続ける場合に次の車線を設定する。
    // Set the exit lane when continuing, including through a fast station.
    if (!_vehicle->endsRoadLegAt(_location->intersection()))
    {
        const Lane* nextLaneCandidate
            = _localRouter->nextLaneWithoutLaneChange(_location->lane());
        if (nextLaneCandidate)
        {
            _location->setNextLane(nextLaneCandidate);
        }
        else
        {
            _location->setNextLane(_location->lane()->nextStraightLane());
        }
    }
    return false;
}

//======================================================================
void VehicleActor::_pause()
{
    /*
     * 発生直後は停止時間および停止回数の計測対象としない
     *
     * Immediately after vehicle's generation, stop time and number of
     * stops are not measured.
     */
    if (!(_vehicle->isAwayFromOriginNode()))
    {
        return;
    }

    _behavior->addPauseDuration(AppMates::getTimeManager().unit());

    ulint pauseDuration
        = AppMates::getTimeManager().time() - _behavior->pauseStartTime();
    if (pauseDuration >= PAUSE_DURATION_THRESHOLD)
    {
        if (pauseDuration - AppMates::getTimeManager().unit()
            < PAUSE_DURATION_THRESHOLD)
        {
            /*
             * 前ステップでは停止と判定されず，今ステップではじめて
             * 停止と判定された場合は停止回数をカウントアップする．
             *
             * If it was not determined to have paused in the previous
             * step and it is determined to have paused for the first
             * time in this step, increment the number of pausing.
             */
            _behavior->incrementNumPausing();
        }
    }
}

//======================================================================
void VehicleActor::_resetPauseState()
{
    _behavior->setNumPausing(0);
    _behavior->setPauseDuration(0);
}

//======================================================================
void VehicleActor::notify()
{
    if (_location->section())
    {
        const_cast<Section*>(_location->section())->addWatchedVehicle(_vehicle);
    }
    else
    {
        const_cast<Intersection*>(_location->intersection())
            ->addWatchedVehicle(_vehicle);
    }
    _behavior->setIsNotifying(true);
}

//======================================================================
void VehicleActor::unnotify()
{
    if (_location->section())
    {
        const_cast<Section*>(_location->section())
            ->eraseWatchedVehicle(_vehicle);
    }
    else
    {
        const_cast<Intersection*>(_location->intersection())
            ->eraseWatchedVehicle(_vehicle);
    }
    _behavior->setIsNotifying(false);
}

//======================================================================
void VehicleActor::postact()
{
    _notifyTrafficCounter();
    if (!_vehicle->routingFailed())
    {
        _applyReroutes();
    }
}

//======================================================================
void VehicleActor::_applyReroutes()
{

    // 経路の再探索
    // Rerouting
    if (_requiresReroute)
    {
        const auto* rear = _location->prevIntersection();
        const auto* front = _location->section()->anotherIntersection(rear);
        // 合法な別方向から残りの経由地や充電先を保って復帰を試みる。
        // Recover from a legal alternative without dropping the original goal.
        const bool recovering = _localRouter->missedTurnExit() == front;
        const bool found = _vehicle->reroute(rear, front, !recovering);
        if (!found && (recovering || _vehicle->strictRouting()))
        {
            if (recovering) _vehicle->failMandatoryTurn(nullptr, rear, front);
            return;
        }
        _globalRoute->resetLastPassedIntersectionIndex();
        _globalRoute->setLastPassedIntersectionIndex(
            _location->prevIntersection());

        _requiresReroute = false;
    }

    // ローカル経路の再探索
    // Local rerouting
    if (_requiresLocalReroute)
    {
        // ただしsection内走行中のみ
        // Only while traveling in a section
        if (_location->section())
        {
            _localRouter->clear();
            ++_localReroutes;
            _localRouter->localReroute(
                _location->section(), _location->lane(), _location->distance());
            if (_vehicle->routingFailed())
            {
                return;
            }
        }
        const Lane* nextLaneCandidate
            = _localRouter->nextLaneWithoutLaneChange(_location->lane());
        if (nextLaneCandidate)
        {
            _location->setNextLane(nextLaneCandidate);
        }
        else
        {
            _location->setNextLane(_location->lane()->nextStraightLane());
        }
        _requiresLocalReroute = false;
    }

    return;
}

//======================================================================
void VehicleActor::_notifyTrafficCounter()
{
    // 各車線の (始点, 終点] を通過順に一度だけ数える。
    // Each lane contributes its own (start, end] interval in travel order.
    // 流出時の探索失敗では、完走した車線だけを記録する。
    // If the exit plan failed, the residual on the proposed lane was not driven.
    if (!_vehicle->routingFailed())
    {
        const double start = _crossedLane ? 0 : _location->oldDistance();
        _location->lane()->counters(&_passedCounters, start, _location->distance());
    }
    for (auto* itr : _passedCounters)
    {
        itr->recordPassedVehicle(_vehicle);
    }
    return;
}

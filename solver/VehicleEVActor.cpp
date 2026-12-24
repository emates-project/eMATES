/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "VehicleEVActor.hpp"
#include "AppMates.hpp"
#include "Blinker.hpp"
#include "CSNodeFast.hpp"
#include "CSNodeNormal.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LocalLaneRouter.hpp"
//#include "RandomNumberGenerator.hpp"
#include "RoadMap.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleEV.hpp"
#include "VehicleEVBodyProperty.hpp"
#include "VehicleBehavior.hpp"
#include "VehicleBodyProperty.hpp"
#include "VehicleDecision.hpp"
#include "VehicleGlobalRoute.hpp"
#include "VehicleLocalRoute.hpp"
#include "VehicleLocation.hpp"
#include "VehicleScene.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "ped/VehiclePedExt.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <cassert>
#include <cmath>

using std::cout;
using std::cerr;
using std::endl;

//======================================================================
void VehicleEVActor::act()
{
    VehicleEV*                   ev   = static_cast<VehicleEV*>(_vehicle);
    const VehicleEVBodyProperty* body = static_cast<const VehicleEVBodyProperty*>(_body);
    // 充電中の処理
    /**
     * @todo 最終的には _onCharging を false に戻して再出発させる必要がある
     * @todo section に車を配置してよいか検討が必要
     */
    if (ev->isChargingInCS())
    {
        // swapTimeのカウントダウン
        int swapTime = ev->swapTime();
        if (swapTime >= 1)
        {
            ev->setSwapTime(swapTime -1);
            _behavior->setSleepDuration( AppMates::getTimeManager().unit());
        }
        else
        // swapTimeがゼロになったら充電
        {
            charge();
        }

        const_cast<Lane*>(_location->lane())
            ->registerAgentToAdd(_vehicle);
        return;
    }

    if (ev->isWaiting())
    {
        _behavior->setSleepDuration( AppMates::getTimeManager().unit());
        const_cast<Lane*>(_location->lane())
            ->registerAgentToAdd(_vehicle);
        return;
    }
    
    // 充電残量が直前ステップで負になった場合
    // 充電切れとしてレーンを閉塞させるため，消去する
    /// @todo 充電切れ判定のタイミングは再考の余地あり
    if (ev->batteryRemain() <= 0)
    {
        if (auto* observation = ev->routeObservation())
        {
            observation->batteryDepleted();
        }
        const_cast<RoadMap*>(_location->roadMap())->addStrandedAgent(ev);
        return;
    }

    // ここから、Vehicleの処理と同じ
    _movesToNextLane = false;

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 加速度および速度の更新
    // Update acceleration and velocity
    _behavior->setAccel(_decision->decidedAccel());
    _renewVelocity();

    // 速度履歴の保存
    // Record velocity history
    if (AppMates::getGVManager()
            .getFlag("VEHICLE_VELOCITY_HISTORY_RECORD")
            && (AppMates::getTimeManager().step()
                - _location->startingStep())
            % (int)AppMates::getGVManager().getNumeric(
                "VEHICLE_VELOCITY_HISTORY_INTERVAL")
            == 0)
    {
        _renewVelocityHistory();
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 休止状態タイマのカウントダウン
    // Countdown timer for inactive state
    if (_behavior->sleepDuration()>0)
    {
        _behavior->addSleepDuration(-AppMates::getTimeManager().unit());
    }
    // 休止状態の開始
    // Start inactive state
    else if (_decision->shouldSleep())
    {
        _behavior->setSleepDuration(1500);
        _decision->setShouldSleep(false);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 距離の更新
    // Update distance
    /**
     * @todo 2次精度にする
     */
    double gain
        = ev->velocity() * AppMates::getTimeManager().unit();
    if (_vehicle->strictRouting() && !_canAdvance(gain))
    {
        return;
    }
    _location->setOldDistance(ev->distance());
    _location->addDistance(gain);
    _location->addDistanceFromInflowBorder(gain);
    _location->addTripLength(gain);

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
            if (_location->section()
                    ->distanceToNext(_location->lane(),
                        _location->distance())<=50
                    && (_localRoute->turning().value()
                        != _blinker->direction()))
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

        // 単路部内では5秒おきに車線変更を判断する
        // Judge lane-change in every 5 seconds in a section
        if (_location->section()
                && (!_decision->isLaneChangeExecutable()
                    && !_decision->isLaneChangeActive()))
        {
            if (((AppMates::getTimeManager().time()
                            - _location->startingTime())%5000==0)
                    && (AppMates::getTimeManager().time()
                        !=_location->startingTime()))
            {
                _requiresLocalReroute = true;
            }
        }
    }
    else
    {
        //--------------------------------------------------------------
        // 次の車線に移る
        // Move to next lane

        // 次の車線を基準にするので，oldDistanceはマイナス
        // oldDistance is negative because it is based on the next lane
        _location->addOldDistance(-(_location->lane()->length()));
        _location->addDistance(-(_location->lane()->length()));

        // VehicleLocationの_lane, _intersection, _sectionの更新
        // Update _lane, _intersection, _section of VehicleLocation
        if (!_location->section())
        {
            assert(_location->intersection());

            // 単路部内の停止回数をクリア
            // Clear the number of pausing in section
            _behavior->setNumPausing(0);

            if (_location->intersection()
                    ->containsLane(_location->nextLane()))
            {
                // 交差点内の次の車線へ
                // To the next lane in the intersection
                _runIntersection2Intersection();
            }
            else
            {
                // 交差点から単路部へ
                // From intersection to sectioS
                _location->setDistanceFromInflowBorder(0);
                _runIntersection2Section();
                if (_blinker->direction()!=Blinker::NONE)
                {
                    _blinker->setNone();
                }
            }
        }
        else
        {
            // ここまで、Vehicleの処理と同じ。
            // [EV]
            Intersection* frontIntersection = _location->section()->intersection(
                    _location->section()->isUp( _location->lane() )
                    );
            if (_location->section()
                    ->containsLane(_location->nextLane()))
            {
                // 単路部内の次の車線へ
                // To the next lane in the section
                _runSection2Section();
            }
            else
            {
                bool enterCS = false;
                if (frontIntersection == ev->targetCS())
                {
                    // A normal CS is also a destination. Recheck on arrival
                    // even when the selection strategy ignored charging time.
                    if (auto* normal = dynamic_cast<CSNodeNormal*>(frontIntersection))
                    {
                        const double seconds = normal->chargingTimeForRouting(ev);
                        enterCS = seconds > 0 && std::isfinite(seconds);
                    }
                    else
                    {
                        enterCS = typeid(*frontIntersection) == typeid(CSNodeFast);
                    }
                }
                if (enterCS)
                {
                    // 単路からCSへ
                    _runSection2CS();
                }
                else
                {
                    // 単路部から交差点へ
                    // From section to intersection
                    _location->setDistanceFromInflowBorder(0);
                    _runSection2Intersection();
                }
            }
        }

        // ここから、Vehicleの処理と同じ

        const_cast<Lane*>(_location->lane())
            ->registerAgentToAdd(_vehicle);
        const_cast<Lane*>(_location->lane())
            ->setLastArrivalTime(AppMates::getTimeManager().time());
    }

#ifdef INCLUDE_PEDESTRIANS
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 上流で停止できず進入してしまう予定の横断歩道レーンへの登録
     *
     * Registration to the crosswalk lane that this vehicle will enter
     * without being able to stop upstream.
     */
    if (ev->pedExt()->requiresNotification())
    {
        ev->pedExt()->notifyCrosswalkLane();
    }
#endif //INCLUDE_PEDESTRIANS

    // ここまでVehicleと同じ

    // 1タイムステップの電力消費量[W]（瞬時値）を求める
    double instantaneousValue = 0;
    // 道路勾配[rad] -- gradient() は百分率
    double theta = atan(_location->lane()->gradient()/100.0);

    // 転がり抵抗 -- rolling friction
    double Froll
        = (body->coeffRollingFriction() * body->bodyWeight() * GRA * cos(theta))
        * _behavior->velocity() * (AppMates::getTimeManager().unit() / 1000.0);

    // 空気抵抗 -- air friction
    double Faero
        = (RHO * body->coeffDrag() * body->frontalProjectedArea() * pow(_behavior->velocity(), 2.0) / 2.0)
        * _behavior->velocity() * (AppMates::getTimeManager().unit() / 1000.0);

    // 勾配抵抗 -- gradient
    double Fhill
        = (body->bodyWeight() * GRA * sin(theta))
        * _behavior->velocity() * (AppMates::getTimeManager().unit() / 1000.0);

    // 加速抵抗 -- inertial force
    double KROT = 0.04 + 0.0025 * pow(body->finalGearRatio(), 2.0);
    double Faccel
        = ((1.0 + KROT) * body->bodyWeight() * _behavior->accel())
        * _behavior->velocity() * (AppMates::getTimeManager().unit() / 1000.0);

    // 運動方程式
    // Chiara Fiori, Kyoungho Ahn, Hesham A. Rakha
    // Power-based electric vehicle energy consumption model: Model development and validation
    // ELSEVIER Applied Energy, Vol.168, 15 April 2016
    // URL : https://www.sciencedirect.com/science/article/abs/pii/S030626191630085X
    instantaneousValue += Froll + Faero + Fhill + Faccel;

    double e = 1.0;
    instantaneousValue *= e;

    if (instantaneousValue >= 0)
    {
        // 等価慣性重量推定式
        // Ricardo Maia, Marco Silva, Rui Araújo, Urbano Nunes
        // Electrical vehicle modeling: A fuzzy logic model for regenerative braking
        // ELSEVIER Expert Systems with Applications, Vol.42, Issue 22, 1 December 2015, pp.8504-8519
        // URL : https://www.sciencedirect.com/science/article/abs/pii/S0957417415004662
        ev->addBatteryRemain( -instantaneousValue / body->mechanicalLoss());
    }
    else
    {
        /**
         * 消費電力が負の場合は回生率をかけてエネルギーを回収
         * 
         * 回生エネルギー効率推定式
         * Chiara Fiori, Kyoungho Ahn, Hesham A. Rakha
         * Power-based electric vehicle energy consumption model: Model development and validation
         * URL : https://www.sciencedirect.com/science/article/abs/pii/S030626191630085X
         * 
         * 回生率は速度依存性を考慮すべき
         * SOCとt-1要素のどちらが結果の精度向上につながったのか不明
         * 
         * @todo SOCへの依存性があるかは要確認
         * 
         */
        ev->addBatteryRemain( -instantaneousValue * ev->regenerativeRate());

    }

    // 消費電力に関係なく電装品分の電力は消費される
    // waitingLineに存在する車両は電力を消費しない
    ev->addBatteryRemain( -ev->accessory());

    // 電池残量は既定値内となる
    // SOCが一定値以下ならば経路探索のフラグを立てる
    if (ev->threshold() && !ev->isRunningToCharge())
    {
        ev->setRunningToCharge(true);
    }
}

//======================================================================
void VehicleEVActor::charge()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    ev->setSwapTime(0);

    Intersection* intersection = const_cast<Intersection*>(_location->intersection());
    CSNodeBase*   csNode       = dynamic_cast<CSNodeBase*>(intersection);
    if (! csNode)
    {
        return;
    }

    csNode->sumCharge(ev->chargingValue());
    csNode->sumOccupancy();

    double chargingValue = csNode->outPower() * 1000.0 * (AppMates::getTimeManager().unit() / 1000.0);
    ev->setChargingValue(chargingValue);
    ev->addBatteryRemain(chargingValue);

    // SOCが0.8以上であれば出発する
    // 急速充電で一般的にこれ以上の充電は無いため
    if (ev->SOC() >= 0.8)
    {
        if (ev->strictRouting() && typeid(*intersection) == typeid(CSNodeFast)
            && !_canLeaveIntersection())
        {
            return;
        }
        ev->setRunningToCharge(false);
        ev->setChargingInCS(false);
        // 削除対象EVを自身に限定
        csNode->removeEV(ev);

        if (typeid(*intersection) == typeid(CSNodeFast))
        {
            VehicleActor::_runIntersection2Section();
            // 充電時間の分だけ滞在時間が過大評価になるのを回避
            // 回避しているのはSectionの滞在時間
            // 旅行時間全体を適正化するために_restartTimeを設定
            _location->setSectionInflowTime(
                AppMates::getTimeManager().time());

            // CS出庫時刻の登録
            ev->setRestartTime(AppMates::getTimeManager().time());
        }
    }
    else
    {
      _behavior->setSleepDuration(AppMates::getTimeManager().unit() * 2);
    }
}

//======================================================================
VehicleEV::CSSearchStrategyFnPtr VehicleEVActor::_resolveStrategy(const std::string& strStrategy)
{
    if (strStrategy == "RANDOM") 
    {
        return &VehicleEV::evalByRandom;
    }
    else if (strStrategy == "EUCLID") 
    {
        return &VehicleEV::evalByEuclid;
    }
    else if (strStrategy == "COST") 
    {
        return &VehicleEV::evalByCost;
    }
    else if (strStrategy == "SUM_COST")
    {
        return &VehicleEV::evalBySumCost;
    }
    else if (strStrategy == "WAITING_SUM_COST")
    {
        return &VehicleEV::evalByWaitingTimeSumCost;
    }
    else if (strStrategy == "FUTURE_WAITING_SUM_COST") 
    {
        // TODO: 今後実装予定 デフォルトの設定へフォールバックする
        return &VehicleEV::evalByWaitingTimeSumCost;
    }
    
    return nullptr;
}

//======================================================================
void VehicleEVActor::_runIntersection2Section()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    _resetPauseState();

    _location->setSection
        (_location->intersection()->nextSection(_location->lane()));

    // 交差点に通過時間を通知
    // Notify passing time to intersection
    int from
        = _location->intersection()->direction(_location->prevIntersection());
    int to = _location->intersection()->direction(_location->section());
    assert(0<=from && from<_location->intersection()->numNexts());
    assert(0<=to && to<_location->intersection()->numNexts());

    if (auto* observation = _vehicle->routeObservation())
    {
        observation->enteredSection(
            _location->prevIntersection(), _location->intersection(),
            _location->section(), *_body->type());
    }

    // リンク旅行時間の記録
    // Record link travel time
    _location->intersection()
        ->linkFlowRecord(from)
        ->recordOutflowFromIntersection(_vehicle, to);
    _location->setSectionInflowTime(AppMates::getTimeManager().time());

    // Intersection::_watchedVehiclesのリセット
    // Reset Intersection::_watchedVehicles
    if (_behavior->isNotifying())
    {
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
        const_cast<Intersection*>(_location->intersection())
            ->eraseWatchedVehicle(_vehicle);
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // [EV] 
    if (ev->isRunningToCharge())
    {
        Intersection* nextIntersection =
            _location->section()->anotherIntersection(_location->intersection());

        Intersection* target = ev->targetCS();

        // 情報参照エージェントはすべて交差点を通過する度に経路探索をする
        if (ev->canReceiveWaitingInfo())
        {
            // 0. ランダム選択
            // 1. ユークリッド距離で最近傍を選択
            // 2. 経路探索による最短コストで選択（エージェント生成時から計算）
            // 3. 現在位置→CS→目的地の総コストを最小化（エージェント生成時から計算）
            // 4. CSでの待ち時間を考慮した総コストを最小化
            // 5. TODO 将来の待ち時間予測を考慮した総コストを最小化（今後拡張予定）
            
            std::string strStrategy = AppMates::getGVManager().getString("CS_SEARCH_STRATEGY_RECV_INFO");
            VehicleEV::CSSearchStrategyFnPtr strategy = _resolveStrategy(strStrategy);

            target = ev->searchCS(strategy);
            if (target)
            {
                ev->setTargetCS(target);
                _setTargetIntoGates(nextIntersection, target);
            }
        }
        // 充電するCSが未決定ならば探索する
        else if (! ev->targetCS())
        {
            /// @todo 目的地がCSに隣接しているときに普通充電させる実装
            // 目的地がCSに隣接しているならば普通充電扱いとする
            // 900000番台で次数1の_goalのnextSectionは一意に定まり，_goalより必ず若いID（intersection(false)）が接続CSにあたる
            // target = dynamic_cast<CSNodeBase*>(_globalRoute->goal()->nextSection(0)->intersection(false));

            // _goal（目的地）がCSノードであれば普通充電であるとし，CS探索不要・_goalで充電するものとする．
            /// @todo CSNodeNormalクラスを使って実現すべき.
            std::string strStrategy = AppMates::getGVManager().getString("CS_SEARCH_STRATEGY_ORDINAL");
            VehicleEV::CSSearchStrategyFnPtr strategy = _resolveStrategy(strStrategy);

            target = ev->searchCS(strategy);
            
            if (target)
            {
                ev->setTargetCS(target);
                _setTargetIntoGates(nextIntersection, target);
            }
        }
    }
    // [EV] ここまで

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 車線変更の失敗などにより、計画経路を維持できなくなる場合がある。
     * そのような状況を検出した際に、ログを出力する。
     *
     * If a lane change fails, the planned route may no longer be feasible.
     * In such cases, this block outputs logs.
     */
    if (_location->prevIntersection())
    {
        Intersection* next
            = _location->intersection()
            ->next(_location->intersection()
                   ->direction(_location->section()));
        if (dynamic_cast<ODNode*>(next)==nullptr
            && _globalRoute->next(_location->intersection(), next)
            ==nullptr)
        {
            if (AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
            {
                cout << "vehicle: " << ev->id()
                     << ", route deviation detected after passing intersection: "
                     << _location->intersection()->id() << endl;

                cout << "prev:" << _location->prevIntersection()->id()
                     << ", curr:" << _location->intersection()->id()
                     << ", next:" << next->id() << endl;
            }
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    _location->setPrevIntersection(_location->intersection());
    _location->setIntersection(nullptr);

    _location->setPrevLane(_location->lane());
    _location->setLane(_location->nextLane());

    // postact() 内で localReroute する
    // localReroute in postact()
    _requiresLocalReroute = true;
}

//======================================================================
void VehicleEVActor::_runSection2CS()
{
    VehicleEV* ev = static_cast<VehicleEV*>(_vehicle);
    const CSNodeBase* cs = static_cast<const CSNodeBase*>(
            _location->section()->nextIntersection(_location->lane())
            );
    _location->setIntersection(cs);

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

    //==================================================

    // 経路選択の際に待ち時間を適切に考慮するために追加
    int from = cs->direction(_location->prevIntersection());
    int to   = cs->direction(_location->section());
    assert(0<=from && from<cs->numNexts());
    assert(0<=to   && to  <cs->numNexts());

    _location->intersection()
        ->linkFlowRecord(from)
        ->recordOutflowFromIntersection(_vehicle, to);

    // Section::_watchedVehicles のリセット
    // Reset Section::_watchedVehicles
    if (_behavior->isNotifying())
    {
        const_cast<Section*>(_location->section())
            ->eraseWatchedVehicle(_vehicle);
        _behavior->setIsNotifying(false);
        _decision->resetLaneChangeFlags();
    }

    // 通り抜け型でないCSでは、CS内で方向転換する（Laneを変える）
    if (cs->deadend())
    {
        // 同じ進行方向でCSの次の交差点がODノードの場合
        _location->setLane(
                cs->lanesTo(_location->section())[0]
                );
    }
    else
    {
        // それ以外はそのままCS内のレーンをセット
        _location->setLane(_location->nextLane());
    }
    _location->setPrevLane(_location->lane()->previousLane(0));
    _location->setSection(nullptr);
    _requiresLocalReroute = true;

    ev->setVisitedCS(cs);
    ev->setTargetCS(nullptr);

    // CSのwaitingLineに入庫した時刻の登録
    ev->setWaitingLineEntryTime(AppMates::getTimeManager().time());

    // 充電EVの登録
    const_cast<CSNodeBase*>(cs)->addEV(ev);
}


//======================================================================
void VehicleEVActor::_setTargetIntoGates(Intersection* nextIntersection, Intersection* target)
{
    if (! nextIntersection || ! target)
    {
        return;
    }

    std::vector<const Intersection*> gates {};
    if (target == _globalRoute->goal())
    {
        // gatesを置き換える
        gates = {nextIntersection, target};
    }
    else
    {
        // gatesにcsを追加する
        _globalRoute->getGatesToPass(gates);
        *(gates.begin()) = nextIntersection;
        gates.insert(gates.begin()+1, target);
    }
    _globalRoute->setGates(gates);
}

/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file Simulator.cpp
 */
#include "Simulator.hpp"
#include "AppMates.hpp"
#include "CSNodeBase.hpp"
#include "ClockerManager.hpp"
#include "Config.hpp"
#include "ConvoyMonitor.hpp"
#include "CustomMessage.hpp"
#include "GVManager.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "LaneBundle.hpp"
#include "LinkFlowMonitor.hpp"
#include "LinkFlowRecord.hpp"
#include "LoggerManager.hpp"
#include "ObjectManager.hpp"
#include "ODNode.hpp"
#include "RouteCacheContainer.hpp"
#include "RouteCacheManager.hpp"
#include "RouterManager.hpp"
#include "ScheduleManager.hpp"
#include "Section.hpp"
#include "SubLaneBundle.hpp"
#include "TimeManager.hpp"
#include "Vehicle.hpp"
#include "VehicleGenerator.hpp"
#include "io/CSIntervalWriter.hpp"
#include "io/ConvoyMonitorBuilder.hpp"
#include "io/ConvoyMonitorWriter.hpp"
#include "io/InflowMonitorBuilder.hpp"
#include "io/InflowMonitorWriter.hpp"
#include "io/LinkFlowMonitorBuilder.hpp"
#include "io/LinkFlowMonitorWriter.hpp"
#include "io/Logger.hpp"
#include "io/MonitorInput.hpp"
#include "io/RoadMapBuilder.hpp"
#include "io/RoadMapShapeWriter.hpp"
#include "io/RouteCacheReader.hpp"
#include "io/RouteCacheWriter.hpp"
#include "io/SignalTimeSeriesWriter.hpp"
#include "io/TrafficCounterBuilder.hpp"
#include "io/TrafficCounterWriter.hpp"
#include "io/VehicleGeneratorBuilder.hpp"
#include "io/VehicleTimeSeriesWriter.hpp"
#include "io/StopCauseWriter.hpp"
#include "FileManager.hpp"
#include "VehicleScene.hpp"
#include "io/VehicleTripWriter.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "ped/InflowPedestrianMonitor.hpp"
#include "ped/InflowPedestrianMonitorBuilder.hpp"
#include "ped/InflowPedestrianMonitorWriter.hpp"
#include "ped/PedestrianTimeSeriesWriter.hpp"
#include "ped/Pedestrian.hpp"
#include "ped/PedestrianGenerator.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sys/stat.h>
#ifdef _OPENMP
#include <omp.h>
#endif //_OPENMP

using namespace std;

//==============================================================================
Simulator::Simulator()
{
    _roadMap        = 0;
    // CS設定のエラーでは車両生成器の構築前に終了する。
    // Invalid station input can end initialization before the generator exists.
    _vehicleGenerator = nullptr;
    _failsLaneCheck = false;
    const auto& gv = AppMates::getGVManager();
    _outputRunInfo = gv.getFlag("FLAG_OUTPUT_RUN_INFO");
    _runInfoInterval = static_cast<ulint>(gv.getNumeric("RUN_INFO_INTERVAL_MS"));
    _nextRunInfoMs = _runInfoInterval;
    if (_outputRunInfo)
    {
        // 再利用した通常ファイルだけ前回の進捗を消す。初回更新まで新規作成しない。
        // Clear a reused regular progress file. Never create one before the first update.
        const auto path = gv.getString("RESULT_RUN_INFO_FILE");
        struct stat previous;
        if (stat(path.c_str(), &previous) == 0 && previous.st_size > 0
            && (previous.st_mode & S_IFMT) == S_IFREG)
        {
            gv.requireDistinctFile("RESULT_RUN_INFO_FILE");
            ofstream clear(path, ios::trunc);
        }
    }

#ifdef INCLUDE_PEDESTRIANS
    _pedExt = new SimulatorPedExt(this);
#endif //INCLUDE_PEDESTRIANS
}

//==============================================================================
Simulator::~Simulator()
{
    if (_vehicleGenerator)
    {
        delete _vehicleGenerator;
    }

    if (_roadMap)
    {
        delete _roadMap;
    }

#ifdef INCLUDE_PEDESTRIANS
    delete _pedExt;
#endif //INCLUDE_PEDESTRIANS
}

//==============================================================================
bool Simulator::getReadyRoadEnvironment()
{
    RoadMapBuilder builder;

    // 地図オブジェクトの作成とレーン整合性チェック
    // Create road map object and check lane consistency
    _roadMap        = builder.buildRoadMap();
    _failsLaneCheck = !_roadMap->checkLaneConnectivity();

    // 交差点の属性 (通行権など) の設定
    // Set intersection attribute (right-of-way, etc.)
    builder.setIntersectionProperty();

    // 単路部の属性 (制限速度，通行権など) の設定
    // Set section attributes (speed limit, right-of-way, etc.)
    builder.setSectionProperty();

    // 信号の作成
    // Create traffic lights
    builder.buildSignals();

    // 経路探索用ネットワークの作成
    // Create network for routing
    AppMates::getRouterManager().setRoadMap(_roadMap);
    AppMates::getRouterManager().getReadyRoutingNetworks();
    AppMates::getRouteCacheManager().setRoadMap(_roadMap);

    // 経路探索ネットワークの初期コストの設定
    for (auto itr : _roadMap->intersections())
    {
        itr.second->initializeLinkFlowObservation();
    }
    AppMates::getRouterManager().setInitialCosts();
    AppMates::getRouterManager().renewCosts();

    // 経路探索結果の読み込み
    // Loading routing results
    if (AppMates::getGVManager().getFlag("FLAG_CACHE_ROUTING_READ"))
    {
        RouteCacheReader reader;
        reader.readRouteCache(_roadMap);
    }

    return true;
}

//==============================================================================
bool Simulator::getReadyMonitors()
{
    assert(_roadMap);

    // どの種類も生成・関連付け・出力準備の前に定義の重複を検査する。
    // Detect conflicts before creating monitors, attaching them or opening files.
    MonitorInput input;
    input.read();

    ObjectManager& objManager = AppMates::getObjectManager();

    // 車両感知器
    // Traffic counters
    {
        TrafficCounterBuilder builder;
        builder.buildTrafficCounters(_roadMap, input);
        TrafficCounterWriter writer;
        for (auto itr : objManager.trafficCounters())
        {
            writer.prepareFiles(itr);
        }
    }

    // リンク旅行時間観測器
    // Link travel time monitors
    {
        LinkFlowMonitorBuilder builder;
        builder.buildLinkFlowMonitors(_roadMap, input);
        LinkFlowMonitorWriter writer;
        for (auto itr : objManager.linkFlowMonitors())
        {
            writer.prepareFile(itr);
        }
    }

    // 流入車両検出器
    // Inflow vehicle monitors
    {
        InflowMonitorBuilder builder;
        builder.buildInflowMonitors(_roadMap, input);
        InflowMonitorWriter writer;
        for (auto itr : objManager.inflowMonitors())
        {
            writer.prepareFile(itr);
        }
    }

    // 車列観測器
    // Vehicle convoy monitors
    {
        ConvoyMonitorBuilder builder;
        builder.buildConvoyMonitors(_roadMap, input);
        ConvoyMonitorWriter writer;
        for (auto itr : objManager.convoyMonitors())
        {
            writer.prepareFile(itr);
        }
    }

#ifdef INCLUDE_PEDESTRIANS
    // 流入歩行者検出器
    // Inflow pedestrian monitors
    {
        InflowPedestrianMonitorBuilder builder;
        builder.buildInflowPedestrianMonitors(_roadMap);
        InflowPedestrianMonitorWriter writer;
        for (auto itr : objManager.inflowPedestrianMonitors())
        {
            writer.prepareFile(itr);
        }
    }
#endif //INCLUDE_PEDESTRIANS

    // 車両生成のないビルドでも施設の時系列を準備する。
    // Prepare the station series even in builds without vehicle generation.
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_CS_INTERVAL"))
    {
        CSIntervalWriter::prepareFile();
    }
    return true;
}

//==============================================================================
bool Simulator::getReadyVehicles()
{
    assert(_roadMap);
    if (!AppMates::getVehicleTypeManager().prepareVehicleType())
    {
        return false;
    }

    VehicleGeneratorBuilder builder(_roadMap);
    _vehicleGenerator = builder.buildVehicleGenerator();
    if (!_vehicleGenerator)
    {
        return false;
    }

    /**
     * @todo 削除を検討
     */
    _vehicleGenerator->setSimulator(this);

    const auto& gv = AppMates::getGVManager();
    if (gv.getFlag("FLAG_USE_EV_EXTERNAL_CS"))
    {
        if (!gv.getFlag("FLAG_CHECK_EV_ROUTE_ENERGY"))
        {
            cerr << "ERROR: FLAG_USE_EV_EXTERNAL_CS requires FLAG_CHECK_EV_ROUTE_ENERGY" << endl;
            return false;
        }
        if (!_roadMap->loadExternalCS(gv.getString("EV_EXTERNAL_CS_FILE"),
                                      gv.getString("EV_EXTERNAL_CS_PURPOSE"))) return false;
        VehicleTripWriter::prepareEVExternalCS();
    }
    if (gv.getFlag("FLAG_OUTPUT_EV_LINK_ENERGY"))
    {
        // 終了時のファイル出力に先立ち検査する。 / Reject aliases before the first step.
        gv.requireDistinctFile("RESULT_EV_LINK_ENERGY_FILE");
    }
    if (gv.getFlag("FLAG_OUTPUT_EV_VISITS"))
    {
        VehicleTripWriter::prepareEVVisits();
    }
    if (gv.getFlag("FLAG_OUTPUT_EV_AUXILIARY"))
    {
        VehicleTripWriter::prepareEVAuxiliary();
    }
    if (gv.getFlag("FLAG_OUTPUT_STOP_CAUSES"))
    {
        gv.requireDistinctFile("RESULT_STOP_CAUSES_FILE");
        _stopCauses.reset(new StopCauseWriter(*AppMates::getFileManager().getOFStream(
            gv.getString("RESULT_STOP_CAUSES_FILE"))));
    }
    if (gv.getFlag("FLAG_OUTPUT_MOTION_DIAGNOSTICS"))
        VehicleTripWriter::prepareMotionDiagnostics();
    if (gv.getFlag("FLAG_OUTPUT_ROUTE_OBSERVATIONS"))
    {
        VehicleTripWriter::prepareRouteObservations();
    }

    return true;
}

//==============================================================================
void Simulator::writeInitializedRoadMap()
{
    // mapInfo.txt
    if (_roadMap)
    {
        RoadMapShapeWriter writer;
        writer.writeRoadMapShape(_roadMap);
    }

    // signal_count.txt
    string fname
        = AppMates::getGVManager().getString("RESULT_SIGNAL_COUNT_FILE");
    ofstream fout(fname.c_str(), ios::out);

    /*
     * 交差点数と信号機の総数の出力
     *   信号機の総数と交差点数とは一致しないので注意．
     *
     * Output the number of intersections and total number of traffic lights
     *   Note that the total number of traffic lights and the number of
     *   intersections do not match.
     */
    int totalNumberOfSignals = 0;
    for (auto itr : _roadMap->signals())
    {
        totalNumberOfSignals += itr.second->intersection()->numNexts();
    }

    fout << _roadMap->signals().size() << endl << totalNumberOfSignals << endl;
    fout.close();
}

//==============================================================================
bool Simulator::run(ulint time)
{
    /*
     * レーンに不整合がある場合は実行を中断する．画面表示により確認するため，
     * 強制終了はおこなわない．
     *
     * Execution is interrupted if there is lane inconsistency. To confirm by
     * the screen display, not terminate forcibly.
     */
    if (failsLaneCheck())
    {
        return false;
    }

    if (time <= AppMates::getTimeManager().time())
    {
        return false;
    }

    while (time > AppMates::getTimeManager().time())
    {
        if (!incrementStep())
        {
            return false;
        }
    }

    return true;
}

//==============================================================================
bool Simulator::incrementStep()
{
    if (AppMates::getRouterManager().routingFailed())
    {
        return false;
    }
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 時刻の更新と表示
    // Update and display time
    AppMates::getTimeManager().increment();
    _printTime();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // エージェントの発生
    // Generate agents

    /*
     * 発生したエージェントは Lane::_tmpAgents に追加されるため，エージェント
     * 情報の更新より前でなければならない．
     *
     * Because the agent that generated is added to Lane::_tmpAgents, it must be
     * done before the update of agent information
     */
#ifdef INCLUDE_VEHICLES
    _startClock("GENERATE");
    _vehicleGenerator->generateVehicle();
    _stopClock("GENERATE");
    // 出発時に計画が成立しなかった車両には、まだ知覚に使える進路がない。
    // Remove failed departure plans before publishing lanes or running perception.
    _roadMap->retireInfeasibleTrips();
    if (AppMates::getRouterManager().routingFailed())
    {
        return false;
    }
#endif //INCLUDE_VEHICLES

#ifdef INCLUDE_PEDESTRIANS
    _startClock("GENERATE_PEDESTRIAN");
    _pedExt->generatePedestrian();
    _stopClock("GENERATE_PEDESTRIAN");
#endif //INCLUDE_PEDESTRIANS

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 環境が保持するエージェントの情報の更新
    // Update agent information retained by the environment
    _startClock("RENEW_AGENT");
    _roadMap->renewRetainedAgentInformation();
    _stopClock("RENEW_AGENT");

    // 経路探索結果コンテナの更新
    // Update route search result containers
    _startClock("RENEW_ROUTE_STORAGE");
    AppMates::getRouteCacheManager().renewContainers();
    _stopClock("RENEW_ROUTE_STORAGE");

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 入退庫と残量更新が完了した同じ時点の情報で待ち時間を計算する。
    // Publish waits from the settled queue and batteries before parallel actions.
    _roadMap->renewEstimatedWaitingTimeInCS();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 環境の更新
    // Update environment
    _startClock("RENEW_ENV");
    AppMates::getScheduleManager().activateEnvironmentItem();
    _stopClock("RENEW_ENV");

    // 全イベント適用後、走行判断の前に交通流と経路費用を更新する。
    // Update link flows and routing costs after all events, before vehicle decisions.
    _startClock("RENEW_PASSTIME");
    _observeLinkFlow();
    _stopClock("RENEW_PASSTIME");

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 前ステップに流出したエージェントの消去
    // Delete agents flow out in the previous step

    /*
     * ObjectManager::_vehicles および Lane::_agents からエージェントを削除する
     * ため，前ステップの結果の出力より後で，さらに今ステップのエージェント
     * 情報の更新より後，かつ，エージェントの認知より前でなければならない．
     *
     * Because the agents are deleted from ObjectManager::_vehicles and
     * Lane::_agents, it must be done after the output of the result in the
     * previous step, after the update of the agent information in this step,
     * and before the recognition of agents in this step.
     */
    _startClock("DELETE_AGENT");
    _roadMap->deleteArrivedAgents();
    _stopClock("DELETE_AGENT");

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // エージェントの認知・判断・行動
    // Recognition, decision-making, action of agents
    // 車両のいない施設も含め、当該ステップの電池側受入量 [J] を初期化する。
    // Reset battery gains [J] before parallel charging, including empty sites.
    for (auto* station : _roadMap->csNodes())
    {
        station->initCharge();
    }
    auto bundles    = _roadMap->usedLaneBundles();
    int  bundleSize = bundles.size();
#ifdef INCLUDE_PEDESTRIANS
    auto pedestrians    = AppMates::getObjectManager().pedestrians();
    int  pedestrianSize = pedestrians.size();
#endif //INCLUDE_PEDESTRIANS

#pragma omp parallel
    {
        // 追加の並列領域を作らず、実際の処理に参加したスレッド数を記録する。
        // Measure the first action team in place. Runtime limits can reduce its size.
#pragma omp master
        {
            if (AppMates::getTimeManager().step() == 1)
            {
#ifdef _OPENMP
                const int team = omp_get_num_threads();
#else
                const int team = 1;
#endif
                amu::msg::status(cout, "first action team size: " + to_string(team));
            }
        }
        //--------------------------------------------------------------
        // 車両: 認知前に必要な処理
        // Vehicle: necessary processing before recognition
#ifdef INCLUDE_VEHICLES
#pragma omp master
        _startClock("PREPERCEIVE");
#pragma omp for schedule(guided)
        for (int i = 0; i < bundleSize; i++)
        {
            bundles[i]->makeAgentsPreperceive();
        }
#pragma omp master
        _stopClock("PREPERCEIVE");
#endif //INCLUDE_VEHICLES

        //--------------------------------------------------------------
        // 車両: 認知
        // Vehicle: recognition
#ifdef INCLUDE_VEHICLES
#pragma omp master
        _startClock("PERCEIVE");
#pragma omp for schedule(guided)
        for (int i = 0; i < bundleSize; i++)
        {
            bundles[i]->makeAgentsPerceive();
        }
#pragma omp master
        _stopClock("PERCEIVE");
#endif //INCLUDE_VEHICLES

        //--------------------------------------------------------------
        // 歩行者: 認知
        // Pedestrian: recognition
#ifdef INCLUDE_PEDESTRIANS
#pragma omp master
        _startClock("PERCEPT_PEDESTRIAN");
#pragma omp for schedule(guided)
        for (int i = 0; i < pedestrianSize; i++)
        {
            pedestrians[i]->perceive();
        }
#pragma omp master
        _stopClock("PERCEPT_PEDESTRIAN");
#endif //INCLUDE_PEDESTRIANS

        //--------------------------------------------------------------
        // 車両: 判断
        // Vehicle: decision-making
#ifdef INCLUDE_VEHICLES
#pragma omp master
        _startClock("MAKEDECISION");
#pragma omp for schedule(guided)
        for (int i = 0; i < bundleSize; i++)
        {
            bundles[i]->makeAgentsDetermine();
        }
#pragma omp master
        _stopClock("MAKEDECISION");
#endif //INCLUDE_VEHICLES

        //--------------------------------------------------------------
        // 歩行者: 判断
        // Pedestrian: decision-making
#ifdef INCLUDE_PEDESTRIANS
#pragma omp master
        _startClock("MAKEDECISION_PEDESTRIAN");
#pragma omp for schedule(guided)
        for (int i = 0; i < pedestrianSize; i++)
        {
            pedestrians[i]->determine();
        }
#pragma omp master
        _stopClock("MAKEDECISION_PEDESTRIAN");
#endif // INCLUDE_PEDESTRIANS

        //--------------------------------------------------------------
        // 車両: 行動
        // Vehicle: action
#ifdef INCLUDE_VEHICLES
#pragma omp master
        _startClock("ACT");
#pragma omp for schedule(guided)
        for (int i = 0; i < bundleSize; i++)
        {
            bundles[i]->makeAgentsAct();
        }
#pragma omp single
        _roadMap->finishQueuedMotions();
#pragma omp master
        _stopClock("ACT");
#endif //INCLUDE_VEHICLES

        //--------------------------------------------------------------
        // 歩行者: 行動
        // Pedestrian: action
#ifdef INCLUDE_PEDESTRIANS
#pragma omp master
        _startClock("WALK_PEDESTRIAN");
#pragma omp for schedule(guided)
        for (int i = 0; i < pedestrianSize; i++)
        {
            pedestrians[i]->act();
        }
#pragma omp master
        _stopClock("WALK_PEDESTRIAN");
#endif //INCLUDE_PEDESTRIANS

        //--------------------------------------------------------------
        // 車両: 行動後に必要な処理
        // Vehicle: necessary processing after action
#ifdef INCLUDE_VEHICLES
#pragma omp master
        _startClock("POSTACT");
#pragma omp for schedule(guided)
        for (int i = 0; i < bundleSize; i++)
        {
            bundles[i]->makeAgentsPostact();
        }
#pragma omp master
        _stopClock("POSTACT");
#endif //INCLUDE_VEHICLES
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 車線の並列走査が終わるまで失敗車両を生存させる。
    // All lane traversals must finish before removing failed EVs.
    // 次の知覚と退出処理より前に読む。 / Read before retirement or the next perception.
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_MOTION_DIAGNOSTICS"))
        VehicleTripWriter::writeMotionDiagnostics();
    if (_stopCauses && !AppMates::getRouterManager().routingFailed())
    {
        auto& time = AppMates::getTimeManager();
        for (const auto* car : AppMates::getObjectManager().vehicles())
        {
            if (const auto* m = car->scene()->motion())
                _stopCauses->sample(car->id(), *m, time.time(), time.unit());
        }
        _stopCauses->endStep(time.time());
    }
    _roadMap->retireInfeasibleTrips();
    _roadMap->deleteStrandedAgents();

    // 並列領域を出てから中断し，失敗したステップを出力しない．
    // Stop after the parallel region, before publishing a partial step.
    if (AppMates::getRouterManager().routingFailed())
    {
        return false;
    }

    // 全車両の処理後に、各施設の実受入量 [J] を一度だけ積算する。
    // Commit accepted battery energy [J] once per station after all EVs finish.
    for (auto* station : _roadMap->csNodes())
    {
        station->integrated(station->instantaneousCharge());
    }

    // モニタリング
    // Monitoring
    _startClock("MONITORING");
    writeMonitorResult();
    _stopClock("MONITORING");

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 時系列データとログの出力
    // Time series data and log output
    _startClock("WRITE_RESULT");
    writeStepResult();
    AppMates::getLoggerManager().writeAllLogs();
    if (_outputRunInfo)
    {
        auto& clock = AppMates::getTimeManager();
        _completedStep = clock.step();
        _completedUnit = clock.unit();
        const std::uint64_t now = clock.time();
        if (now >= _nextRunInfoMs)
        {
            writeRunInfo();
            // 境界を複数越えても1回。予定は時刻0基準でずらさない。
            // Publish once per crossing. Keep boundaries anchored to time zero.
            if (_runInfoInterval)
            {
                _nextRunInfoMs = (now / _runInfoInterval + 1) * _runInfoInterval;
            }
        }
    }
    _stopClock("WRITE_RESULT");

    return true;
}

//==============================================================================
void Simulator::_printTime() const
{
    if (AppMates::getGVManager().getFlag("FLAG_VERBOSE")
        && AppMates::getTimeManager().time() % 1000 == 0)
    {
        cout << "Time: " << AppMates::getTimeManager().time() / 1000 << " [s]"
             << endl;
    }
}

//==============================================================================
void Simulator::_startClock(const string& clockerName)
{
#ifdef MEASURE_TIME
    AppMates::getClockerManager().startClock(clockerName);
#endif //MEASURE_TIME
}

//==============================================================================
void Simulator::_stopClock(const string& clockerName)
{
#ifdef MEASURE_TIME
    AppMates::getClockerManager().stopClock(clockerName);
#endif //MEASURE_TIME
}

//==============================================================================
void Simulator::_observeLinkFlow()
{
#ifdef INCLUDE_VEHICLES
    if (AppMates::getTimeManager().time()
            % (static_cast<int>(
                AppMates::getGVManager().getNumeric("INTERVAL_RENEW_LINK_FLOW")
                * 1000))
        == 0)
    {
        for (auto itr : _roadMap->unsignalizedIntersections())
        {
            AppMates::getScheduleManager().requestLinkFlowObservation(itr);
        }
    }

    AppMates::getScheduleManager().finalizeLinkFlowObservations();

    // 公開済みの車線順を利用し、走行判断前に同じ方向の観測窓で集計する。
    // Sample published lanes before actions. Use the actual directional link window.
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_LANE_QUEUES"))
    {
        auto& clock = AppMates::getTimeManager();
        for (auto* monitor : AppMates::getObjectManager().convoyMonitors())
        {
            monitor->sampleQueues(clock.time(), clock.unit());
            const auto* flow = monitor->section()->linkFlowRecord(monitor->isUp());
            if (flow->windowStart() == clock.time())
                ConvoyMonitorWriter().writeQueues(*monitor, true);
        }
    }

    /*
     * 経路探索用ネットワークのコストの更新
     *   上記リンク旅行時間の更新後でなければならない
     *
     * Update network costs for routing
     *   Must be after update link travel times above
     */
    AppMates::getRouterManager().renewCosts();
#endif //INCLUDE_VEHICLES
}

//==============================================================================
void Simulator::writeRunInfo() const
{
    if (!_outputRunInfo || _publishedStep == _completedStep) return;
    string   fname = AppMates::getGVManager().getString("RESULT_RUN_INFO_FILE");
    ofstream fout(fname.c_str(), ios::trunc);
    if (fout)
    {
        fout << _completedStep << '\n' << _completedUnit << '\n';
        fout.close();
        if (fout) _publishedStep = _completedStep;
    }
}

//==============================================================================
void Simulator::writeMonitorResult()
{
    GVManager&     gv         = AppMates::getGVManager();
    ObjectManager& objManager = AppMates::getObjectManager();

    bool outputsDetailed   = gv.getFlag("FLAG_OUTPUT_TRAFFIC_COUNTER_D");
    bool outputsAggregated = gv.getFlag("FLAG_OUTPUT_TRAFFIC_COUNTER_S");
    TrafficCounterWriter counterWriter;
    for (auto counter : objManager.trafficCounters())
    {
        if (outputsDetailed || outputsAggregated)
        {
            counter->aggregateRecords();
            counterWriter.writeRecords(
                counter, outputsDetailed, outputsAggregated);
        }

        // 出力設定にかかわらず、このステップの通過記録だけを消去する。
        // Discard this step's passages even when both outputs are disabled.
        for (auto component : counter->components())
        {
            component->clearRecords();
        }
    }

    outputsDetailed   = gv.getFlag("FLAG_OUTPUT_LINK_FLOW_MONITOR_D");
    outputsAggregated = gv.getFlag("FLAG_OUTPUT_LINK_FLOW_MONITOR_S");
    LinkFlowMonitorWriter linkWriter;
    for (auto* monitor : objManager.linkFlowMonitors())
    {
        if (outputsDetailed || outputsAggregated)
        {
            linkWriter.writeRecord(monitor, outputsDetailed, outputsAggregated);
        }
        // 通過記録と出力指示は当該ステップ限り。集計値はそのまま保持する。
        // Expire passages and the publication request, preserving link statistics.
        monitor->clearRecords();
        monitor->setOutputsInCurrentStep(false);
    }

    if (gv.getFlag("FLAG_OUTPUT_INFLOW_MONITOR"))
    {
        InflowMonitorWriter writer;
        for (auto itr : objManager.inflowMonitors())
        {
            writer.writeRecord(itr);
        }
    }

    if (gv.getFlag("FLAG_OUTPUT_CONVOY_MONITOR"))
    {
        ConvoyMonitorWriter writer;
        for (auto itr : objManager.convoyMonitors())
        {
            itr->monitorLanes();
            writer.writeRecord(itr);
        }
    }

#ifdef INCLUDE_PEDESTRIANS
    if (gv.getFlag("FLAG_OUTPUT_INFLOW_MONITOR"))
    {
        InflowPedestrianMonitorWriter writer;
        for (auto itr : objManager.inflowPedestrianMonitors())
        {
            writer.writeRecord(itr);
        }
    }
#endif //INCLUDE_PEDESTRIANS
}

//==============================================================================
void Simulator::writeStepResult() const
{
    GVManager& gv = AppMates::getGVManager();
    if (gv.getFlag("FLAG_OUTPUT_CS_INTERVAL"))
    {
        CSIntervalWriter::writeStep(*_roadMap);
    }

    if (gv.getFlag("FLAG_OUTPUT_TIMELINE_VEHICLE_D")
        || gv.getFlag("FLAG_OUTPUT_TIMELINE_S"))
    {
        VehicleTimeSeriesWriter writer;
        writer.writeVehiclesData();
    }
#ifdef INCLUDE_PEDESTRIANS
    if (gv.getFlag("FLAG_OUTPUT_TIMELINE_PEDESTRIAN_D")
        || gv.getFlag("FLAG_OUTPUT_TIMELINE_S"))
    {
        PedestrianTimeSeriesWriter writer;
        writer.writePedestriansData();
    }
#endif //INCLUDE_PEDESTRIANS
    if (gv.getFlag("FLAG_OUTPUT_TIMELINE_SIGNAL_D"))
    {
        SignalTimeSeriesWriter writer;
        writer.writeSignalsData(_roadMap);
    }
}

//==============================================================================
void Simulator::writeResultAtExit() const
{
    if (_stopCauses) _stopCauses->finish();
    // 異常終了時も未完了ステップの時刻を使わない。
    // On controlled interruption, flush the last completed step only.
    writeRunInfo();
    const auto& gv = AppMates::getGVManager();
    if (_roadMap && _vehicleGenerator && gv.getFlag("FLAG_OUTPUT_LANE_QUEUES"))
    {
        for (auto* monitor : AppMates::getObjectManager().convoyMonitors())
            ConvoyMonitorWriter().writeQueues(*monitor, false);
    }
    if (_roadMap && _vehicleGenerator && gv.getFlag("FLAG_OUTPUT_EV_LINK_ENERGY"))
    {
        LinkFlowMonitorWriter().writeEnergy(*_roadMap);
    }
    if (_roadMap && _roadMap->isolatedTripCount())
    {
        cerr << "WARNING: isolated charging plan failures: "
             << _roadMap->isolatedTripCount() << endl;
    }
    if (gv.getFlag("FLAG_OUTPUT_ROUTE_OBSERVATIONS") || gv.getFlag("FLAG_OUTPUT_EV_AUXILIARY")
        || gv.getFlag("FLAG_OUTPUT_EV_VISITS") || gv.getFlag("FLAG_TRACE_LANE_LOOKAHEAD"))
    {
        for (auto* vehicle : AppMates::getObjectManager().vehicles())
        {
            VehicleTripWriter::writeRouteObservation(vehicle, nullptr);
        }
    }

    // 構築中の入力エラーでは、既存のキャッシュにも触れない。
    // A failed road-map build must leave the previous cache intact.
    if (_roadMap && !AppMates::getRouterManager().routingFailed()
        && gv.getFlag("FLAG_CACHE_ROUTING_WRITE"))
    {
        RouteCacheWriter writer;
        writer.writeRouteCache(_roadMap);
    }
}

//==============================================================================
bool Simulator::failsLaneCheck() const
{
    if (_failsLaneCheck)
    {
        ostringstream ss;
        ss << "lane connectivity error occurred" << " - cannot run simulation";
        amu::msg::warn(ss.str());
        return true;
    }
    return false;
}

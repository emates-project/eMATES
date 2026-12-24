/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleTripWriter.cpp
 */
#include "VehicleTripWriter.hpp"
#include "../AppMates.hpp"
#include "../FileManager.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../ObjectManager.hpp"
#include "../RouterManager.hpp"
#include "../TimeManager.hpp"
#include "../VehicleBodyProperty.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <vector>

using namespace std;

namespace
{
    ostream& observationFile(const char* key)
    {
        return *AppMates::getFileManager().getOFStream(
            AppMates::getGVManager().getString(key));
    }

    string nodeId(const Intersection* node)
    {
        return node ? node->id() : "";
    }
}

//======================================================================
void VehicleTripWriter::prepareRouteObservations()
{
    const auto& gv = AppMates::getGVManager();
    const auto trips = gv.getString("RESULT_VEHICLE_TRIP_FILE");
    const auto observations = gv.getString("RESULT_ROUTE_OBSERVATIONS_FILE");
    const auto events = gv.getString("RESULT_ROUTE_EVENTS_FILE");
    if (observations == events || observations == trips || events == trips)
    {
        cerr << "ERROR: Route observations, events and vehicle trips require "
                "distinct output files." << endl;
        exit(EXIT_FAILURE);
    }
    observationFile("RESULT_ROUTE_OBSERVATIONS_FILE")
        << "vehicle_id,vehicle_type,start_ms,recorded_ms,requested_origin,"
           "requested_waypoints,requested_goal,final_goal,actual_exit,status,"
           "search_failures,goal_changes,relaxed_choices,prohibited_entries\n";
    observationFile("RESULT_ROUTE_EVENTS_FILE")
        << "vehicle_id,time_ms,event,from,via,to,reason\n";
}

//======================================================================
void VehicleTripWriter::writeRouteObservation(
    Vehicle* vehicle, const Intersection* exitNode)
{
    const auto* obs = vehicle->routeObservation();
    if (!obs)
    {
        return;
    }

    // 退出先は実際に車両を削除するODノードでのみ確定する．
    // Only the OD node removing this vehicle can establish its actual exit.
    const auto now = AppMates::getTimeManager().time();
    const char* status = "exited";
    if (vehicle->routingFailed())
    {
        status = "routing_failed";
    }
    else if (!exitNode)
    {
        status = obs->stranded ? "stranded" : "unfinished";
        if (!obs->stranded && (AppMates::getRouterManager().routingFailed()
                              || now < AppMates::getGVManager().getMaxTime()))
        {
            status = "interrupted";
        }
    }

    const auto& gates = obs->requested;
    auto& out = observationFile("RESULT_ROUTE_OBSERVATIONS_FILE");
    out << vehicle->id() << ',' << *vehicle->body()->type() << ',';
    if (vehicle->location()->lane())
    {
        out << vehicle->location()->startingTime();
    }
    out << ',' << now << ',' << nodeId(gates.front()) << ',';
    for (size_t i = 1; i + 1 < gates.size(); ++i)
    {
        out << (i == 1 ? "" : "|") << nodeId(gates[i]);
    }
    out << ',' << nodeId(gates.back()) << ','
        << nodeId(vehicle->globalRoute()->goal()) << ',' << nodeId(exitNode)
        << ',' << status << ',' << obs->searchFailures
        << ',' << obs->goalChanges << ',' << obs->relaxedChoices << ','
        << obs->prohibitedEntries << '\n';

    // Flush the vehicle's events here, outside parallel routing and movement.
    if (obs->events.empty())
    {
        return;
    }
    auto& events = observationFile("RESULT_ROUTE_EVENTS_FILE");
    for (const auto& event : obs->events)
    {
        events << vehicle->id() << ',' << event.time << ',' << event.kind << ','
               << nodeId(event.from) << ',' << nodeId(event.via) << ','
               << nodeId(event.to) << ',' << event.reason << '\n';
    }
}

//======================================================================
void VehicleTripWriter::writeVehicleTrip(Vehicle* vehicle)
{
    ofstream* fout = AppMates::getFileManager().getOFStream(
        AppMates::getGVManager().getString("RESULT_VEHICLE_TRIP_FILE"));

    *fout << vehicle->id() << "," << *(vehicle->body()->type()) << ","
          << vehicle->location()->startingTime() << ","
          << AppMates::getTimeManager().time() << ","
          << (AppMates::getTimeManager().time()
              - vehicle->location()->startingTime())
          << "," << vehicle->globalRoute()->start()->id() << ","
          << vehicle->globalRoute()->goal()->id() << ","
          << vehicle->location()->tripLength() << endl;

    fout->close();
}

//======================================================================
void VehicleTripWriter::writeVehicleTripEV(VehicleEV* vehicle)
{
    ofstream* fout = AppMates::getFileManager().getOFStream(
        AppMates::getGVManager().getString("RESULT_VEHICLE_TRIP_FILE"));
    if (!(fout->good()))
    {
        cout << "[ERROR] cannot open file - "
             << AppMates::getGVManager().getString(
                 "RESULT_VEHICLE_TRIP_FILE") << endl;
        exit(EXIT_FAILURE);
    }

    *fout << vehicle->id() << ","
          << *(vehicle->body()->type()) << ","
          << vehicle->location()->startingTime() << ","
          << AppMates::getTimeManager().time() << ","
          << (AppMates::getTimeManager().time()
              - vehicle->location()->startingTime()) << ","

          // CSでの充電時間を記録
          // まずCSの待ち行列に追加された時刻
          << vehicle->waitingLineEntryTime() << "," //5
          // 充電開始時刻(上下の２つは同じ値になることもある)
          << vehicle->startChargingTime() << "," //6
          // CSの出庫時刻
          << vehicle->restartTime() << "," //7
          // それにあわせて全旅行時間から割り引く
          << (AppMates::getTimeManager().time() - vehicle->location()->startingTime())
             - (vehicle->restartTime() - vehicle->waitingLineEntryTime()) << "," //8 充電除く移動時間
          << AppMates::getTimeManager().time() - vehicle->location()->startingTime() << "," //9 総移動時間
          << vehicle->startChargingTime() - vehicle->waitingLineEntryTime() << "," //10 充電待ち時間
          << vehicle->restartTime() - vehicle->startChargingTime() << "," //11 充電時間
          << vehicle->restartTime() - vehicle->waitingLineEntryTime() << "," //12 CS滞在時間
          << vehicle->globalRoute()->start()->id() << "," //13
          << vehicle->globalRoute()->goal()->id() << "," //14
          << vehicle->location()->tripLength() << "," //15 移動距離
          // 充電が行われたCSのID
          << (vehicle->visitedCS() ? vehicle->visitedCS()->id() : "") << "," //16
          //CS到着時のSoC
          << vehicle->SOC() << ","; //17
          // EVが実際に消えた地点を記録(初期設定（GoalID）とは別)
          // 待ち時間情報を受け取れるかどうか.
          // 受け取れる場合は1,受け取れない場合は0
          *fout << (vehicle->canReceiveWaitingInfo() ? "1" : "0");

          *fout << endl;

    // fout->close()はFileManagerで行われる
    // fout->close() will be done in FileManager
}

//======================================================================
void VehicleTripWriter::writeAllVehiclesTrip()
{
    ofstream* fout = AppMates::getFileManager().getOFStream(
        AppMates::getGVManager().getString("RESULT_VEHICLE_TRIP_FILE"));

    for (auto itr : AppMates::getObjectManager().vehicles())
    {
        *fout << itr->id() << "," << *(itr->body()->type()) << ","
              << itr->location()->startingTime() << "," << "******"
              << ","
              << (AppMates::getTimeManager().time()
                  - itr->location()->startingTime())
              << "," << itr->globalRoute()->start()->id() << ","
              << itr->globalRoute()->goal()->id() << ","
              << itr->location()->tripLength() << endl;
    }

    fout->close();
}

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
#include "../Lane.hpp"
#include "../Section.hpp"
#include "../Signal.hpp"
#include "../VehicleScene.hpp"
#include "../LaneTraversalTrace.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../RouterManager.hpp"
#include "../TimeManager.hpp"
#include "../VehicleBodyProperty.hpp"
#include "../VehicleEVEnergy.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <cassert>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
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
void VehicleTripWriter::prepareMotionDiagnostics()
{
    AppMates::getGVManager().requireDistinctFile("RESULT_MOTION_DIAGNOSTICS_FILE");
    observationFile("RESULT_MOTION_DIAGNOSTICS_FILE")
        << setprecision(numeric_limits<double>::max_digits10)
        << "time_ms,step_ms,vehicle_id,road_id,lane_id,node_id,position_m,stop_room_m,"
           "main,sub,before_mps,requested_mps2,after_mps,actual_mps2,brake_max_mps2,"
           "decision,decision_gap_m,decision_speed_mps,bound,bound_source,room_m,"
           "clearance_limited,boundary_limited,excess,turn\n";
}

//==============================================================================
void VehicleTripWriter::writeMotionDiagnostics()
{
    // 車両なしのビルドでは出力先の初期化自体がない。
    // No output was prepared in a build without vehicles.
    const auto& vehicles = AppMates::getObjectManager().vehicles();
    if (vehicles.empty()) return;
    auto& clock = AppMates::getTimeManager();
    const double dt = clock.unit();
    const auto& trace = AppMates::getGVManager().getString("MOTION_TRACE_VEHICLE");
    auto& out = observationFile("RESULT_MOTION_DIAGNOSTICS_FILE");
    for (const auto* car : vehicles)
    {
        const auto* scene = car->scene();
        const auto* m = scene->motion();
        if (!m || !m->lane) continue;
        const double actual = (m->applied - m->speed) / dt * 1.e6;
        const double brake = -car->body()->maxDeceleration() * 1.e6;
        const bool excess = actual < -brake - 1.e-6;
        if (!excess && !m->limited && !m->boundary && trace != "all" && trace != car->id())
            continue;

        // 行動後は別のレーンにいることがある。信号は行動前の単路から辿る。
        // The vehicle may have moved to a different lane during this step.
        const auto* lane = m->lane;
        const auto* section = dynamic_cast<const Section*>(lane->parent());
        out << clock.time() << ',' << clock.unit() << ',' << car->id() << ','
            << lane->parent()->id() << ',' << lane->id() << ',';
        if (section)
        {
            const bool up = section->isUp(lane);
            const auto* node = section->intersection(up);
            const auto* signal = node->signal();
            const int dir = node->direction(section->intersection(!up));
            out << node->id() << ',' << m->position << ','
                << section->distanceToNext(lane, m->position) - car->bodyLength() / 2 << ',';
            if (signal && dir >= 0)
                out << static_cast<int>(signal->mainColor(dir)) << ','
                    << static_cast<int>(signal->subColor(dir));
            else out << ',';
        }
        else out << ',' << m->position << ",,,";
        out << ',' << m->speed * 1000 << ',' << m->requested * 1.e6 << ','
            << m->applied * 1000 << ',' << actual << ',' << brake << ',';
        if (m->leader)
            out << m->leader->vlTypeString() << ',' << m->leader->distance() << ','
                << m->leader->velocity() * 1000;
        else out << m->decision << ",,";
        out << ',' << m->boundName() << ',' << m->source << ',';
        if (m->bound != MotionObservation::Bound::None)
            out << scene->frontClearance();
        out << ',' << m->limited << ',' << m->boundary << ',' << excess << ',' << m->turn << '\n';
    }
}

//==============================================================================
void VehicleTripWriter::prepareEVExternalCS()
{
    AppMates::getGVManager().requireDistinctFile("RESULT_EV_EXTERNAL_CS_FILE");
    observationFile("RESULT_EV_EXTERNAL_CS_FILE")
        << setprecision(numeric_limits<double>::max_digits10)
        << "vehicle_id,exit_id,approach_id,actual_exit_ms,actual_exit_soc,actual_exit_j,"
           "options_reason,station_id,plan_reason,forecast_arrival_j,forecast_final_j,"
           "forecast_charge_j,forecast_distance_m,forecast_travel_s,forecast_wait_s,"
           "forecast_service_s,forecast_cost_yen,terminal_target_j,forecast_shortfall_j\n";
}

namespace
{
    void writeExternal(const VehicleEV& ev, const Intersection& exit)
    {
        const auto* approach = ev.location()->prevIntersection();
        const auto* map = ev.location()->roadMap();
        if (!map || !approach) return;
        const auto now = AppMates::getTimeManager().time();
        const auto& body = *static_cast<const VehicleEVBodyProperty*>(ev.body());
        const auto options = map->externalCS().forecast(
            exit.id(), approach->id(), now,
            {ev.batteryRemain(), body.batteryCapacityWs(), ev.routingReserveJ()}, body.chargingCurve());
        if (!options.boundary) return;

        auto& out = observationFile("RESULT_EV_EXTERNAL_CS_FILE");
        const auto prefix = [&]() {
            out << ev.id() << ',' << exit.id() << ',' << approach->id() << ',' << now << ','
                << ev.SOC() << ',' << ev.batteryRemain() << ',' << options.reason();
        };
        if (!options.configured)
        {
            prefix();
            out << ",,,,,,,,,,,,\n";
        }
        for (const auto& plan : options.plans)
        {
            prefix();
            out << ',' << plan.station << ',' << plan.reason();
            if (!plan.feasible())
            {
                out << ",,,,,,,,,,\n";
                continue;
            }
            out << ',';
            if (!plan.station.empty()) out << plan.arrivalJ;
            out << ',' << plan.finalJ << ',' << plan.chargeJ << ',' << plan.distanceM
                << ',' << plan.travelSeconds << ',' << plan.waitSeconds << ','
                << plan.serviceSeconds << ',' << plan.costYen << ',' << plan.terminalTargetJ
                << ',' << plan.shortfallJ << '\n';
        }
    }
}

//======================================================================
void VehicleTripWriter::prepareEVVisits()
{
    AppMates::getGVManager().requireDistinctFile("RESULT_EV_VISITS_FILE");
    observationFile("RESULT_EV_VISITS_FILE")
        << setprecision(numeric_limits<double>::max_digits10)
        << "vehicle_id,trip_start_ms,visit_index,cs_id,entry_ms,charge_start_ms,"
           "charge_end_ms,restart_ms,removal_ms,recorded_ms,state,wait_ms,service_ms,dwell_ms,"
           "entry_soc,charge_end_soc,recorded_soc";
    if (AppMates::getGVManager().getFlag("FLAG_SELECT_CS_QUANTITY"))
        observationFile("RESULT_EV_VISITS_FILE") << ",planned_kwh,confirmed_kwh,accepted_kwh,"
            "billed_kwh,price_yen_per_kwh,payment_yen,shortfall_kwh,stop_reason";
    observationFile("RESULT_EV_VISITS_FILE") << '\n';
}

namespace
{
    void writeVisits(const VehicleEV& ev, const Intersection* exitNode)
    {
        using Stage = ChargingVisit::Stage;
        const auto now = AppMates::getTimeManager().time();
        auto& out = observationFile("RESULT_EV_VISITS_FILE");
        const auto& visits = ev.chargingVisits();
        const auto recordedSOC = ev.SOC();
        const bool quantities = AppMates::getGVManager().getFlag("FLAG_SELECT_CS_QUANTITY");
        if (visits.empty() && ev.location()->lane())
        {
            // まだCSに着いていない車両の打切り時にも残量を記録する。
            // Preserve a trip snapshot even if the run stops before the first visit.
            out << ev.id() << ',' << ev.location()->startingTime()
                << ",0,,,,,,," << now << ",unvisited,0,0,0,,," << recordedSOC
                << (quantities ? ",,,,,,,," : "") << '\n';
        }
        size_t index = 0;
        for (const auto& visit : visits)
        {
            const auto times = visit.durations(now);
            const bool removed = exitNode == visit.station && visit.stage == Stage::Charged;
            const char* state = visit.stage == Stage::Waiting ? "waiting"
                : visit.stage == Stage::Charging ? "charging"
                : visit.stage == Stage::Restarted ? "restarted"
                : removed ? "removed" : "charged";
            out << ev.id() << ',' << ev.location()->startingTime() << ',' << ++index
                << ',' << visit.station->id() << ',' << visit.entry << ',';
            if (visit.stage >= Stage::Charging) out << visit.start;
            out << ',';
            if (visit.stage >= Stage::Charged) out << visit.finish;
            out << ',';
            if (visit.stage == Stage::Restarted) out << visit.restart;
            out << ',';
            if (removed) out << now;
            out << ',' << now << ',' << state << ',' << times.wait << ','
                << times.service << ',' << times.dwell << ',' << visit.entrySOC << ',';
            if (visit.stage >= Stage::Charged) out << visit.finishSOC;
            out << ',' << recordedSOC;
            if (quantities)
            {
                const auto& q = visit.quantity;
                const auto unit = charging_quantity::kWh;
                if (!q.plan.enabled) out << ",,,,,,,,";
                else out << ',' << q.plan.requestJ / unit << ',' << q.confirmedJ / unit
                         << ',' << q.acceptedJ / unit << ',' << q.billedKWh
                         << ',' << q.plan.pricePerKWh << ',' << q.paymentYen()
                         << ',' << q.shortfallJ() / unit << ',' << q.reason;
            }
            out << '\n';
        }
    }
}

//======================================================================
void VehicleTripWriter::prepareEVAuxiliary()
{
    AppMates::getGVManager().requireDistinctFile("RESULT_EV_AUXILIARY_FILE");
    observationFile("RESULT_EV_AUXILIARY_FILE")
        << setprecision(numeric_limits<double>::max_digits10)
        << "vehicle_id,vehicle_type,recorded_ms,mode,base_J,hvac_J,total_J,"
           "stopped_base_J,stopped_hvac_J\n";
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
    if (const auto* trace = vehicle->laneTrace())
    {
        ostringstream out;
        trace->write(out, vehicle->id(), nodeId(vehicle->globalRoute()->goal()),
                     exitNode ? exitNode->id() : "-");
#pragma omp critical(out_critical)
        cout << out.str();
    }
    // 退出時または計算終了時に1回だけ、経路観測の設定と独立に記録する。
    // Record once on removal or at shutdown, independently of route observations.
    if (exitNode && AppMates::getGVManager().getFlag("FLAG_USE_EV_EXTERNAL_CS"))
    {
        if (const auto* ev = dynamic_cast<const VehicleEV*>(vehicle))
        {
            writeExternal(*ev, *exitNode);
        }
    }
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_EV_VISITS"))
    {
        if (const auto* ev = dynamic_cast<const VehicleEV*>(vehicle))
        {
            writeVisits(*ev, exitNode);
        }
    }
    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_EV_AUXILIARY"))
    {
        if (const auto* ev = dynamic_cast<const VehicleEV*>(vehicle))
        {
            const auto& energy = ev->auxiliaryEnergy();
            observationFile("RESULT_EV_AUXILIARY_FILE")
                << ev->id() << ',' << *ev->body()->type() << ','
                << AppMates::getTimeManager().time() << ','
                << (ev->hasSplitAuxiliary() ? "split" : "combined") << ','
                << energy.baseJ << ',' << energy.hvacJ << ','
                << energy.baseJ + energy.hvacJ << ','
                << energy.stoppedBaseJ << ',' << energy.stoppedHvacJ << '\n';
        }
    }
    const auto* obs = vehicle->routeObservation();
    if (!obs)
    {
        return;
    }

    // 退出先は実際に車両を削除するODノードでのみ確定する．
    // Only the OD node removing this vehicle can establish its actual exit.
    const auto now = AppMates::getTimeManager().time();
    // 許可された代替目的地も現目標として扱う。実退出先は必ず残す。
    // An explicit replacement goal is valid. Always preserve the physical exit.
    const char* status = exitNode == vehicle->globalRoute()->goal()
        ? "exited" : "unintended_exit";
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

    // 6～8列は最終訪問の時刻。9～13列はトリップ全体の時間。
    // Columns 6–8 refer to the last visit. Durations in 9–13 span the trip.
    const auto now = AppMates::getTimeManager().time();
    const auto start = vehicle->location()->startingTime();
    const auto elapsed = now - start;
    const auto& visits = vehicle->chargingVisits();
    ChargingVisit::Durations total;
    for (const auto& visit : visits)
    {
        const auto times = visit.durations(now);
        if (times.dwell > elapsed - total.dwell)
        {
            cerr << "ERROR: CS dwell exceeds trip duration for EV "
                 << vehicle->id() << endl;
            exit(EXIT_FAILURE);
        }
        total.wait += times.wait;
        total.service += times.service;
        total.dwell += times.dwell;
    }
    *fout << vehicle->id() << "," << *(vehicle->body()->type()) << ","
          << start << "," << now << "," << elapsed << ","
          << vehicle->waitingLineEntryTime() << ","
          << vehicle->startChargingTime() << ","
          << (visits.empty() ? 0 : visits.back().finish) << ","
          << (elapsed - total.dwell) << "," << elapsed << ","
          << total.wait << "," << total.service << "," << total.dwell << ","
          << vehicle->globalRoute()->start()->id() << "," //13
          << vehicle->globalRoute()->goal()->id() << "," //14
          << vehicle->location()->tripLength() << "," //15 移動距離
          // 充電が行われたCSのID
          << (vehicle->visitedCS() ? vehicle->visitedCS()->id() : "") << "," //16
          // 互換性のため18列目は出力時のSoC。各訪問の値は evVisits.csv。
          // Keep column 18 as SOC at trip recording. See evVisits.csv for visit snapshots.
          << vehicle->SOC() << "," //17
          // 待ち時間情報を受信できるか / Can receive waiting information.
          << (vehicle->canReceiveWaitingInfo() ? "1" : "0") << endl;

    // fout->close()はFileManagerで行われる
    // fout->close() will be done in FileManager
}

//======================================================================
namespace
{
    ofstream& tripFile()
    {
        return *AppMates::getFileManager().getOFStream(
            AppMates::getGVManager().getString("RESULT_VEHICLE_TRIP_FILE"));
    }

    void writeUnfinishedRow(ostream& out, const Vehicle* vehicle)
    {
        const auto start = vehicle->location()->startingTime();
        out << vehicle->id() << "," << *(vehicle->body()->type()) << ","
            << start << ",******," << (AppMates::getTimeManager().time() - start)
            << "," << vehicle->globalRoute()->start()->id() << ","
            << vehicle->globalRoute()->goal()->id() << ","
            << vehicle->location()->tripLength() << endl;
    }
}

void VehicleTripWriter::writeUnfinishedTrip(const Vehicle* vehicle)
{
    writeUnfinishedRow(tripFile(), vehicle);
}

//======================================================================
void VehicleTripWriter::writeAllVehiclesTrip()
{
    auto& out = tripFile();
    for (auto* vehicle : AppMates::getObjectManager().vehicles())
    {
        writeUnfinishedRow(out, vehicle);
    }
    out.close();
}

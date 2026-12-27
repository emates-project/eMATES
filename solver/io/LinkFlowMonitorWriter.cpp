/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file LinkFlowMonitorWriter.cpp
 */
#include "LinkFlowMonitorWriter.hpp"
#include "../AppMates.hpp"
#include "../FileManager.hpp"
#include "../GVManager.hpp"
#include "../LinkFlowMonitor.hpp"
#include "../LinkFlowRecord.hpp"
#include "../RoadMap.hpp"
#include "../Intersection.hpp"
#include "../Section.hpp"
#include "../TimeManager.hpp"
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <cassert>
#include <iomanip>
#include <limits>
#include <map>

using namespace std;

//==============================================================================
void LinkFlowMonitorWriter::writeEnergy(const RoadMap& road) const
{
    auto& out = *AppMates::getFileManager().getOFStream(
        AppMates::getGVManager().getString("RESULT_EV_LINK_ENERGY_FILE"));
    out << setprecision(numeric_limits<double>::max_digits10)
        << "start_ms,end_ms,closed,from_id,via_id,to_id,vehicle_type,count,"
           "net_mean_wh,net_variance_wh2,net_wh,propulsion_wh,auxiliary_wh,"
           "accepted_regen_wh,unmet_wh\n";
    auto& clock = AppMates::getTimeManager();
    const map<string, Intersection*> nodes(road.intersections().begin(), road.intersections().end());
    for (const auto& pair : nodes)
    {
        const Intersection* via = pair.second;
        for (int from = 0; from < via->numNexts(); ++from)
        {
            const auto* flow = via->linkFlowRecord(from);
            const auto& energy = flow->energy();
            auto write = [&](ulint start, ulint end, int closed, const EVLinkEnergy::Bins& bins)
            {
                for (const auto& item : bins)
                {
                    const auto& key = item.first;
                    const auto& stats = item.second;
                    const auto& totals = stats.totals;
                    out << start << ',' << end << ',' << closed << ','
                        << via->next(from)->id() << ',' << via->id() << ',';
                    if (key.second != EVLinkEnergy::SectionKey)
                    {
                        out << via->next((from + key.second) % via->numNexts())->id();
                    }
                    out << ',' << key.first << ',' << stats.count << ','
                        << stats.meanJ / 3600.0 << ',' << stats.varianceJ2() / (3600.0 * 3600.0)
                        << ',' << totals.netJ / 3600.0 << ',' << totals.propulsionJ / 3600.0
                        << ',' << totals.auxiliaryJ / 3600.0 << ',' << totals.acceptedRegenJ / 3600.0
                        << ',' << totals.unmetJ / 3600.0 << '\n';
                }
            };
            for (const auto& window : energy.closed())
            {
                write(window.startMs, window.endMs, 1, window.bins);
            }
            // Include exits at the last simulated timestamp, without publishing a forecast.
            write(flow->windowStart(), clock.time() + clock.unit(), 0, energy.unfinishedWindow());
        }
    }
}

//==============================================================================
void LinkFlowMonitorWriter::prepareFile(LinkFlowMonitor* monitor) const
{
    assert(monitor);

    // 観測器1つにつき最大2つのファイルが必要
    // Up to 2 files required per 1 monitor
    {
        ofstream* fout = AppMates::getFileManager().getOFStream(
            _detailedFilename(monitor).c_str());

        *fout << "#section[" << monitor->section()->id() << "], is_up("
              << (monitor->isUp() ? "1" : "0") << ")" << endl
              << "#time, lane, vehicle_id, vehicle_type, "
              << "origin, destination, "
              << "link_travel_time, num_of_stops, stop_duration" << endl;

        fout->close();
    }
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    {
        ofstream* fout = AppMates::getFileManager().getOFStream(
            _aggregatedFilename(monitor).c_str());

        *fout << "#section[" << monitor->section()->id() << "], is_up("
              << (monitor->isUp() ? "1" : "0") << ")" << endl
              << "#time, volume, density, space_mean_speed" << endl;

        fout->close();
    }
}

//==============================================================================
void LinkFlowMonitorWriter::writeRecord(
    LinkFlowMonitor* monitor, //
    bool outputsDetailedFile, bool outputsAggregatedFile) const
{
    if (!monitor)
    {
        return;
    }

    ulint time = AppMates::getTimeManager().time();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 詳細データの出力
    // Output detail file
    if (outputsDetailedFile)
    {
        ofstream* fout = AppMates::getFileManager().getOFStream(
            _detailedFilename(monitor).c_str());

        for (auto itr : monitor->passRecords())
        {
            *fout << time << ","               //
                  << itr->laneId() << ","      //
                  << itr->vehicleId() << ","   //
                  << itr->vehicleType() << "," //
                  << itr->startId() << ","     //
                  << itr->goalId() << ","      //
                  << itr->travelTime() << ","  //
                  << itr->numStops() << ","    //
                  << itr->stopTime() << endl;
        }
        fout->close();
    }
    monitor->clearRecords();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 集計データの出力
    // Output aggregate data
    if (outputsAggregatedFile && monitor->outputsInCurrentStep())
    {
        ofstream* fout = AppMates::getFileManager().getOFStream(
            _aggregatedFilename(monitor).c_str());

        LinkFlowRecord* record
            = monitor->section()->linkFlowRecord(monitor->isUp());

        *fout << time << ", "
              << record->volumeInSection() * 3600000.0    // [veh/ms]->[veh/h]
              << ", "                                     //
              << record->densityInSection() * 1000.0      // [veh/m]->[veh/km]
              << ", "                                     //
              << record->meanVelocityInSection() * 3600.0 // [m/ms]->[km/h]
              << endl;                                    //
        fout->close();
        monitor->setOutputsInCurrentStep(false);
    }
}

//==============================================================================
const string LinkFlowMonitorWriter::_detailedFilename(
    LinkFlowMonitor* monitor) const
{
    string outputDir
        = AppMates::getGVManager().getString("RESULT_INSTRUMENT_DIRECTORY");
    string prefix = AppMates::getGVManager().getString(
        "RESULT_LINK_FLOW_MONITOR_D_PREFIX");
    string fname = outputDir + prefix + monitor->id() + ".txt";

    return fname;
}

//==============================================================================
const string LinkFlowMonitorWriter::_aggregatedFilename(
    LinkFlowMonitor* monitor) const
{
    string outputDir
        = AppMates::getGVManager().getString("RESULT_INSTRUMENT_DIRECTORY");
    string prefix = AppMates::getGVManager().getString(
        "RESULT_LINK_FLOW_MONITOR_S_PREFIX");
    string fname = outputDir + prefix + monitor->id() + ".txt";

    return fname;
}

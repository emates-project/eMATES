/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file ConvoyMonitorWriter.cpp
 */
#include "ConvoyMonitorWriter.hpp"
#include "../AppMates.hpp"
#include "../ConvoyMonitor.hpp"
#include "../FileManager.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../Section.hpp"
#include "../Lane.hpp"
#include "../ObjectInLane.hpp"
#include "../TimeManager.hpp"
#ifdef INCLUDE_TRAMS
#include "../tram/TramLaneInSection.hpp"
#endif //INCLUDE_TRAMS
#include <cstdlib>
#include <iomanip>

using namespace std;

namespace
{
    string queueFile(const ConvoyMonitor& monitor)
    {
        return AppMates::getGVManager().getString("RESULT_INSTRUMENT_DIRECTORY")
            + "queue" + monitor.id() + ".csv";
    }
}

//======================================================================
void ConvoyMonitorWriter::prepareFile(ConvoyMonitor* monitor) const
{
    assert(monitor);

    ofstream* fout = AppMates::getFileManager().getOFStream(
        _filename(monitor).c_str());

    *fout << "#section[" << monitor->section()->id() << "], is_up("
          << (monitor->isUp() ? "1" : "0") << ")" << endl;
    *fout << "#time, lane, distance_to_downstream_intersection" << endl;

    fout->close();

    if (AppMates::getGVManager().getFlag("FLAG_OUTPUT_LANE_QUEUES"))
    {
        auto* csv = AppMates::getFileManager().getOFStream(queueFile(*monitor));
        *csv << "start_ms,end_ms,closed,from,to,lane,count,head_m,tail_m,length_m,"
                "max_count,max_length_m,queued_ms,blocked_ms,valid,excluded_steps,"
                "excluded_ms,boundary_excluded_ms\n";
        csv->close();
    }
}

//======================================================================
void ConvoyMonitorWriter::writeRecord(ConvoyMonitor* monitor) const
{
    if (!monitor)
    {
        return;
    }

    if (AppMates::getTimeManager().time()
            % (static_cast<int>(AppMates::getGVManager().getNumeric(
                   "INTERVAL_CONVOY_MONITOR"))
               * 1000)
        != 0)
    {
        return;
    }

    ofstream* fout = AppMates::getFileManager().getOFStream(
        _filename(monitor).c_str());

    *fout << AppMates::getTimeManager().time();
    for (auto itr : monitor->records())
    {
        *fout << "," << itr.second->laneId() << ","
              << itr.second->distance();
    }
    *fout << endl;

    fout->close();
}

//======================================================================
void ConvoyMonitorWriter::writeQueues(ConvoyMonitor& monitor, bool closed) const
{
    if (!monitor.queueMs()) return;
    auto* out = AppMates::getFileManager().getOFStream(queueFile(monitor));
    const auto now = monitor.queueEndMs();
    const auto* road = monitor.section();
    const auto& from = road->intersection(!monitor.isUp())->id();
    const auto& to = road->intersection(monitor.isUp())->id();
    *out << setprecision(12);
    for (const auto& row : monitor.records())
    {
        const auto& w = row.second->queue.window();
        *out << now - monitor.queueMs() << ',' << now << ',' << closed
             << ',' << from << ',' << to << ',' << row.first << ',' << w.count
             << ',' << w.head << ',' << w.tail << ',' << w.length()
             << ',' << w.maxCount << ',' << w.maxLength
             << ',' << w.queuedMs << ',' << w.blockedMs << ',' << w.valid
             << ',' << w.excludedSteps << ',' << w.excludedMs
             << ',' << w.boundaryExcludedMs << '\n';
    }
    out->close();
    monitor.resetQueues();
}

//======================================================================
const string ConvoyMonitorWriter::_filename(
    ConvoyMonitor* monitor) const
{
    string outputDir = AppMates::getGVManager().getString(
        "RESULT_INSTRUMENT_DIRECTORY");
    string prefix = AppMates::getGVManager().getString(
        "RESULT_CONVOY_MONITOR_PREFIX");
    string fname = outputDir + prefix + monitor->id() + ".txt";
    return fname;
}

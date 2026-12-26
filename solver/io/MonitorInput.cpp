/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#include "MonitorInput.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../TimeManager.hpp"
#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <map>

using namespace std;
using namespace amu::converter;
using namespace amu::string_operator;

namespace
{
enum class Kind { Counter, Link, Inflow, Convoy };

[[noreturn]] void invalidMonitor(
    const string& file, size_t line, const string& reason)
{
    cerr << "ERROR: " << file << ":" << line << ": " << reason << endl;
    exit(EXIT_FAILURE);
}

// 出力フラグにかかわらず、集計境界が計算刻みと一致することを確認する。
// Validate exact sampling boundaries even if both outputs are disabled.
ulint counterInterval(
    const string& file, size_t line, const string& id, const string& field)
{
    const ulint step = AppMates::getTimeManager().unit();
    ulint interval = 0;
    for (const char c : field)
    {
        if (c < '0' || c > '9'
            || interval > (numeric_limits<ulint>::max() - (c - '0')) / 10)
        {
            interval = 0;
            break;
        }
        interval = interval * 10 + (c - '0');
    }
    if (!interval || !step || interval % step)
    {
        invalidMonitor(
            file, line, "traffic counter ID=" + id + " interval_ms=" + field
                + " expected a positive integer multiple of step_ms=" + to_string(step));
    }
    return interval;
}

vector<MonitorInput::Row> readRows(
    Kind kind, const string& key, const string& name)
{
    const auto& gv = AppMates::getGVManager();
    const string file = gv.getString(key);
    const string status = "read " + name + " file (" + gv.stripDataDir(file) + ") ... ";
    ifstream fin(file);
    if (!fin)
    {
        amu::msg::status(cout, status + "not found");
        return {};
    }
    amu::msg::status(cout, status);

    // IDは種類ごとに独立。設置先が1枠の種類だけ設置先も検証する。
    // IDs are scoped by kind. Only single-slot placements must be unique.
    map<string, size_t> idLines, siteLines;
    vector<MonitorInput::Row> rows;
    const size_t columns = kind == Kind::Counter ? 5 : (kind == Kind::Inflow ? 2 : 3);
    size_t lineNumber = 0;
    string line;
    while (getline(fin, line))
    {
        ++lineNumber;
        getAdjustString(&line);
        if (line.empty()) continue;
        vector<string> tokens;
        getTokens(&tokens, line, ',');
        if (tokens.size() != columns)
        {
            if (kind == Kind::Counter)
            {
                invalidMonitor(
                    file, lineNumber, "traffic counter ID="
                        + (tokens.empty() ? "?" : tokens[0])
                        + " expected id,from,to,distance,interval_ms (step_ms="
                        + to_string(AppMates::getTimeManager().unit()) + "), got " + line);
            }
            amu::msg::warn("invalid " + name + " file format - " + line);
            continue;
        }

        const auto normalize = [&](size_t i, size_t digits) {
            if (tokens[i].empty() || tokens[i].find_first_not_of("0123456789") != string::npos)
            {
                invalidMonitor(file, lineNumber, name + " invalid ID in column " + to_string(i + 1));
            }
            return formatId(tokens[i], digits);
        };
        MonitorInput::Row row;
        row.id   = normalize(0, NUM_FIGURE_FOR_MONITOR);
        row.from = normalize(1, NUM_FIGURE_FOR_INTERSECTION);
        if (kind != Kind::Inflow)
        {
            row.to = normalize(2, NUM_FIGURE_FOR_INTERSECTION);
        }
        const auto id = idLines.emplace(row.id, lineNumber);
        if (!id.second)
        {
            invalidMonitor(
                file, lineNumber, name + " duplicate ID=" + row.id
                    + ", first registered on line " + to_string(id.first->second));
        }
        if (kind == Kind::Link || kind == Kind::Inflow)
        {
            const string site = kind == Kind::Link
                ? "directed link " + row.from + "->" + row.to
                : "origin " + row.from;
            const auto placed = siteLines.emplace(site, lineNumber);
            if (!placed.second)
            {
                invalidMonitor(
                    file, lineNumber, name + " ID=" + row.id + " conflicts on " + site
                        + ", first registered on line " + to_string(placed.first->second));
            }
        }
        if (kind == Kind::Counter)
        {
            row.distance = tokens[3];
            row.interval = counterInterval(file, lineNumber, row.id, tokens[4]);
        }
        rows.push_back(row);
    }
    amu::msg::status(cout, status + "done");
    return rows;
}
}

void MonitorInput::read()
{
    counters = readRows(Kind::Counter, "TRAFFIC_COUNTER_FILE", "traffic counter");
    links = readRows(Kind::Link, "LINK_FLOW_MONITOR_FILE", "link travel monitor");
    inflows = readRows(Kind::Inflow, "INFLOW_MONITOR_FILE", "inflow monitor");
    convoys = readRows(Kind::Convoy, "CONVOY_MONITOR_FILE", "convoy monitor");
}

/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file SectionPropertyReader.cpp
 */
#include "SectionPropertyReader.hpp"
#include "../AppMates.hpp"
#include "../Config.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../Lane.hpp"
#include "../RoadMap.hpp"
#include "../ScheduleManager.hpp"
#include "../Section.hpp"
#include "../SpeedLimitItem.hpp"
#include "../TimeManager.hpp"
#include "../VehicleType.hpp"
#include <array>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <string>
#include <vector>
#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>

using namespace std;
using namespace amu::converter;
using namespace amu::string_operator;

namespace
{
struct SpeedPeriod
{
    ulint begin;
    ulint end; // 旧3列形式のみ終了なし (0) / 0 only for unbounded legacy rows
    double kmh;
};

bool readTimeMs(const string& field, ulint& time)
{
    if (field.find_first_not_of("0123456789") != string::npos) return false;
    istringstream input(field);
    return (input >> time) && input.eof();
}

// 方向ごとに実効速度の変化点を求め、実走と経路予測で共有する。
// Resolve the effective changes once per direction for both driving and forecasts.
void scheduleLimits(Section* section, bool up, const vector<SpeedPeriod>& periods)
{
    map<ulint, vector<const SpeedPeriod*>> boundaries;
    for (const auto& period : periods)
    {
        boundaries[period.begin].push_back(&period);
        if (period.end) boundaries[period.end]; // 終了のみの境界 / expiry only
    }

    // 開始順、同時なら入力順に積む。上の規制が終わるまで隠れた失効行も除く。
    // Push in start order, then file order. Pop expired rows as they resurface.
    vector<const SpeedPeriod*> active;
    const double fallback = section->speedLimit(up);
    double previous = fallback;
    for (const auto& boundary : boundaries)
    {
        const ulint at = boundary.first;
        active.insert(active.end(), boundary.second.begin(), boundary.second.end());
        while (!active.empty() && active.back()->end && active.back()->end <= at)
        {
            active.pop_back();
        }
        const double limit = active.empty() ? fallback : active.back()->kmh;
        if (limit == previous) continue;
        previous = limit;
        if (at == 0)
        {
            section->setSpeedLimit(up, limit);
        }
        else
        {
            auto* item = new SpeedLimitItem(at, section, up, limit);
            section->addSpeedLimitItem(item);
            AppMates::getScheduleManager().addEnvironmentItem(at, item);
        }
    }
}
}

//==============================================================================
bool SectionPropertyReader::setSpeedLimit()
{
    assert(_roadMap);
    GVManager& gv    = AppMates::getGVManager();
    string     fname = gv.getString("SPEED_LIMIT_FILE");

    ostringstream ss;
    ss << "read speed limit file (" << gv.stripDataDir(fname) << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return true;
    }
    amu::msg::status(cout, ss.str());

    map<Section*, array<vector<SpeedPeriod>, 2>> periods;
    string line;
    size_t lineNumber = 0;
    while (getline(fin, line))
    {
        ++lineNumber;
        getAdjustString(&line);
        if (line.empty()) continue;

        vector<string> tokens;
        getTokens(&tokens, line, ',');
        if (tokens.size() != 3 && tokens.size() != 5)
        {
            cerr << "WARNING: " << fname << ":" << lineNumber
                 << ": invalid speed limit file format - " << line << endl;
            continue;
        }

        SpeedPeriod period = {};
        const size_t offset = tokens.size() - 3;
        if (offset && (!readTimeMs(tokens[0], period.begin)
                       || !readTimeMs(tokens[1], period.end)
                       || period.end <= period.begin))
        {
            cerr << "ERROR: " << fname << ":" << lineNumber
                 << ": invalid speed limit interval, expected 0 <= begin < end in ms - "
                 << line << endl;
            exit(EXIT_FAILURE);
        }
        istringstream speed(tokens.back());
        if (!(speed >> period.kmh) || !speed.eof() || !isfinite(period.kmh)
            || period.kmh < 0)
        {
            cerr << "ERROR: " << fname << ":" << lineNumber
                 << ": invalid speed limit (km/h) - " << line << endl;
            exit(EXIT_FAILURE);
        }

        const string from = formatId(tokens[offset], NUM_FIGURE_FOR_INTERSECTION);
        const string to = formatId(tokens[offset + 1], NUM_FIGURE_FOR_INTERSECTION);
        bool isUp;
        Section* section = _roadMap->section(from, to, isUp);
        if (!section)
        {
            cerr << "WARNING: " << fname << ":" << lineNumber
                 << ": read speed limit - section connecting intersection[" << from
                 << "]<->intersection[" << to << "] does not exist." << endl;
            continue;
        }
        periods[section][isUp].push_back(period);
    }

    for (const auto& entry : periods)
    {
        scheduleLimits(entry.first, false, entry.second[0]);
        scheduleLimits(entry.first, true, entry.second[1]);
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

//==============================================================================
bool SectionPropertyReader::setTrafficControl()
{
    assert(_roadMap);
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("TRAFFIC_CONTROL_SECTION_FILE");
    ostringstream ss;
    ss << "read traffic control file (" << gv.stripDataDir(fname) << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return true;
    }
    amu::msg::status(cout, ss.str());

    while (fin.good())
    {
        string         line;
        vector<string> tokens;
        if (!getTokens(&fin, &line, &tokens, ','))
        {
            break;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() < 4)
        {
            cerr << "WARNING: invalid traffic control file format - " << line
                 << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        bool   allowListMode = true;
        string beginInterId  = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);
        string endInterId    = formatId(tokens[1], NUM_FIGURE_FOR_INTERSECTION);
        /*
         * tokens[2]が'+'なら許可リスト， '-'なら禁止リストに登録
         *
         * If tokens[2] is '+', add vehicle types to allow list,
         * and if '-', add vehicle types to deny list. 
         */
        if (tokens[2] == "+")
        {
            allowListMode = true;
        }
        else if (tokens[2] == "-")
        {
            allowListMode = false;
        }
        else
        {
            cerr << "WARNING: read traffic control - "
                 << "The 3rd column must be \"+\" or \"-\" in line:" << endl
                 << line << endl;
            continue;
        }

        bool     isUp;
        Section* section = _roadMap->section(beginInterId, endInterId, isUp);
        if (!section)
        {
            cerr << "WARNING: read traffic control - "
                 << "section connecting intersection[" << beginInterId
                 << "]<->intersection[" << endInterId << "] does not exist."
                 << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        if (allowListMode)
        {
            // 車種を単路部の許可リストに登録
            // Add vehicle types to the allow list of the section
            for (unsigned int i = 3; i < tokens.size(); i++)
            {
                section->addAllowedVehicleType(isUp, VehicleType(tokens[i]));
            }
        }
        else
        {
            // 車種を単路部を禁止リストに登録
            // Add vehicle types to the deny list of the section
            for (unsigned int i = 3; i < tokens.size(); i++)
            {
                section->addDeniedVehicleType(isUp, VehicleType(tokens[i]));
            }
        }
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

//==============================================================================
bool SectionPropertyReader::setRoutingProbability()
{
    assert(_roadMap);
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("ROUTING_PROBABILITY_FILE");
    ostringstream ss;
    ss << "read routing probability file (" << gv.stripDataDir(fname)
       << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return true;
    }
    amu::msg::status(cout, ss.str());

    while (fin.good())
    {
        string         line;
        vector<string> tokens;
        if (!getTokens(&fin, &line, &tokens, ','))
        {
            break;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() < 4)
        {
            cerr << "WARNING: invalid routing probability file format" << " - "
                 << line << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        string beginInterId = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);
        string endInterId   = formatId(tokens[1], NUM_FIGURE_FOR_INTERSECTION);

        bool     isUp;
        Section* section = _roadMap->section(beginInterId, endInterId, isUp);
        if (!section)
        {
            cerr << "WARNING: read routing probability - "
                 << "section connecting intersection[" << beginInterId
                 << "]<->intersection[" << endInterId << "] does not exist."
                 << endl;
            continue;
        }

        double probability = stod(tokens[2]);

        for (unsigned int i = 3; i < tokens.size(); i++)
        {
            VehicleType type(tokens[i].c_str());
            section->addRoutingProbability(isUp, type, probability);
        }
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

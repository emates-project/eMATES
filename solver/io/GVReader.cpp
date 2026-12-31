/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file GVReader.cpp
 */
#include "GVReader.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../VehicleEVActor.hpp"

#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>
#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>

using namespace std;
using namespace amu::string_operator;

//======================================================================
bool GVReader::readGV(GVManager* gv)
{
    string fname = gv->getString("GV_INIT_FILE");
    const string ordinary = "CS_SEARCH_STRATEGY_ORDINAL";
    const string receiver = "CS_SEARCH_STRATEGY_RECV_INFO";
    // Reinitialize both defaults on every run, including runs without init.txt.
    VehicleEVActor::configureStrategy(false, gv->getString(ordinary), ordinary);
    VehicleEVActor::configureStrategy(true, gv->getString(receiver), receiver);

    string headwaySource;
    ostringstream ss;
    ss << "read init file (" << gv->stripDataDir(fname) << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return false;
    }
    amu::msg::status(cout, ss.str());

    // 描画時に登録するキーとビルド依存のキー。manual-settings で照合する。
    // Keys registered later by the GUI or in optional builds. Checked by manual-settings.
    using Type = GVManager::Type;
    static const unordered_map<string, Type> optional {
        {"VIS_VIEW_SIZE", Type::Numeric},
        {"VIS_VIEW_CENTER_X", Type::Numeric},
        {"VIS_VIEW_CENTER_Y", Type::Numeric},
        {"VIS_VIEW_CENTER_Z", Type::Numeric},
        {"VIS_VIEW_DIRECTION_X", Type::Numeric},
        {"VIS_VIEW_DIRECTION_Y", Type::Numeric},
        {"VIS_VIEW_DIRECTION_Z", Type::Numeric},
        {"VIS_VIEW_UPVECTOR_X", Type::Numeric},
        {"VIS_VIEW_UPVECTOR_Y", Type::Numeric},
        {"VIS_VIEW_UPVECTOR_Z", Type::Numeric},
        {"VIS_SHOW_ANALOG_CLOCK", Type::Flag},
        {"VIS_CLOCK_START_HOUR", Type::Numeric},
        {"VIS_CLOCK_START_MINUTE", Type::Numeric},
        {"VIS_TEXTURE_DIR", Type::String},
        {"VIS_BACKGROUND_TEXTURE_FILE", Type::String},
        {"VIS_BACKGROUND_TEXTURE_XMIN", Type::Numeric},
        {"VIS_BACKGROUND_TEXTURE_XMAX", Type::Numeric},
        {"VIS_BACKGROUND_TEXTURE_YMIN", Type::Numeric},
        {"VIS_BACKGROUND_TEXTURE_YMAX", Type::Numeric},
        {"VIS_BACKGROUND_CREDIT_STRING", Type::String},
        {"VIS_SIMPLE_MAP", Type::Flag},
        {"VIS_NO_MAP", Type::Flag},
        {"VIS_SIGNAL", Type::Flag},
        {"VIS_INTER_ID", Type::Flag},
        {"VIS_LANE_INTER", Type::Flag},
        {"VIS_LANE_SECTION", Type::Flag},
        {"VIS_LANE_ID", Type::Flag},
        {"VIS_CONNECTOR_ID_MODE", Type::Numeric},
        {"VIS_CS_ID", Type::Flag},
        {"VIS_CS_VALUE", Type::Flag},
        {"VIS_VEHICLE_ID", Type::Flag},
        {"VIS_VEHICLE_SOC", Type::Flag},
        {"VIS_VEHICLE_COLOR_MODE", Type::Numeric},
        {"VIS_VELOCITY_COLOR_MODE", Type::Numeric},
        {"VIS_VELOCITY_RATE_THRESHOLD", Type::Numeric},
        {"VIS_ROUTING_LINK_PROP_MODE", Type::Numeric},
        {"VIS_ROUTING_NODE_PROP_MODE", Type::Numeric},
        {"VIS_PEDESTRIAN_ID", Type::Flag},
        {"VIS_PEDESTRIAN_VELOCITY", Type::Flag},
        {"VIS_SUBNETWORK", Type::Flag},
        {"VIS_SUBSECTION_ID", Type::Flag},
        {"VIS_SUBSECTION_SHAPE", Type::Flag},
        {"PEDESTRIAN_INFLOW_MONITOR_FILE", Type::String},
        {"GENERATE_PEDESTRIAN_FILE", Type::String},
        {"TRAM_LINE_FILE", Type::String},
        {"TRAM_SPEED_LIMIT", Type::Numeric},
    };

    size_t lineNumber = 0;
    string line;
    while (getline(fin, line))
    {
        ++lineNumber;
        getAdjustString(&line);
        if (line.empty()) continue;
        const size_t eq = line.find('=');
        const string key = line.substr(0, eq);
        const string value = eq == string::npos ? "" : line.substr(eq + 1);
        const string source = fname + ":" + to_string(lineNumber) + ": " + line;
        const auto invalid = [&](const string& expected) {
            cerr << "ERROR: " << source << " - expected " << expected << endl;
            exit(EXIT_FAILURE);
        };
        if (key == ordinary || key == receiver)
        {
            VehicleEVActor::configureStrategy(
                key == receiver, value, fname + ":" + to_string(lineNumber) + ": " + key);
            gv->resetString(key, value);
            continue;
        }
        if (key.find("DIRECTORY") != string::npos)
        {
            cerr << "WARNING: " << source << " - cannot reset a directory" << endl;
            continue;
        }
        if (key == "MAX_TIME")
        {
            if (value.empty() || value.find_first_not_of("0123456789") != string::npos)
                invalid("unsigned integer milliseconds");
            errno = 0;
            const unsigned long ms = strtoul(value.c_str(), nullptr, 10);
            if (errno == ERANGE) invalid("unsigned integer milliseconds in range");
            gv->resetMaxTime(ms);
            continue;
        }
        Type type = gv->registeredType(key);
        if (type == Type::Unknown)
        {
            const auto it = optional.find(key);
            if (it == optional.end())
            {
                cerr << "WARNING: " << source << " - unknown key, ignoring" << endl;
                continue;
            }
            type = it->second;
        }
        if (type == Type::String)
        {
            if (key == "CS_SELECTION_RULE" && value != "ARGMIN" && value != "TOP_K_LOGIT")
                invalid("ARGMIN or TOP_K_LOGIT");
            if (eq == string::npos || value.find('=') != string::npos)
                invalid("key=value");
            if (key == "CS_DEFER_POINTS" && !value.empty())
            {
                string ids;
                for (size_t start = 0;;)
                {
                    const size_t end = value.find(',', start);
                    const auto id = value.substr(start, end - start);
                    if (id.empty() || id.size() > NUM_FIGURE_FOR_INTERSECTION
                        || id.find_first_not_of("0123456789") != string::npos)
                        invalid("comma-separated intersection IDs of one to six digits");
                    if (!ids.empty()) ids += ',';
                    ids += string(NUM_FIGURE_FOR_INTERSECTION - id.size(), '0') + id;
                    if (end == string::npos) break;
                    start = end + 1;
                }
                gv->resetString(key, ids);
                continue;
            }
            gv->resetString(key, value);
            continue;
        }
        if (type == Type::Flag)
        {
            string lower = value;
            transform(lower.begin(), lower.end(), lower.begin(),
                      [](unsigned char c) { return std::tolower(c); });
            if (lower != "true" && lower != "false") invalid("true or false");
            gv->resetFlag(key, lower == "true");
            continue;
        }

        // 数値は文字列の末尾まで読み、オーバーフロー・非有限値を拒否。
        // Validate the entire numeric field, including range and finiteness.
        char* end;
        errno = 0;
        const double number = std::strtod(value.c_str(), &end);
        const bool valid = errno != ERANGE && end != value.c_str()
            && end == value.c_str() + value.size() && std::isfinite(number);
        if ((key == "EV_COMM_PREDICTION_TIME_SLOT" || key == "EV_LINK_ENERGY_MIN_SAMPLES"
             || key == "CS_LOGIT_K")
            && (!valid || number < 1 || number > numeric_limits<int>::max()
                || std::trunc(number) != number))
        {
            invalid("a positive integer in [1, " + to_string(numeric_limits<int>::max()) + "]");
        }
        if (key == "EV_ROUTING_RESERVE_SOC" && (!valid || number < 0 || number > 1))
        {
            cerr << "ERROR: EV_ROUTING_RESERVE_SOC must be in [0,1] - " << source << endl;
            exit(EXIT_FAILURE);
        }
        if (!valid) invalid("a finite number without a unit suffix");
        if (key == "DRIVER_HEADWAY_SPREAD_S" && number < 0)
            invalid("a nonnegative headway half-width [s]");
        if (key == "LMRS_SYNC" || key == "LMRS_COOP")
        {
            if (number < 0 || number > 1) invalid("a threshold in [0,1]");
        }
        else if (key.find("LMRS_") == 0
                 && (number <= 0 || number > numeric_limits<double>::max() / 2000.))
            invalid("a positive, representable distance or time");
        if (key == "DRIVER_START_DELAY_MAX_S"
            && (number < 0 || number > numeric_limits<ulint>::max() / 1000.))
            invalid("a nonnegative start delay in seconds representable in milliseconds");
        if (key == "YELLOW_LOGIT_BETA" && number < 0)
            invalid("a nonnegative yellow logit coefficient in 1/m");
        if (key == "YELLOW_REACTION_TIME" && number < 0)
            invalid("a nonnegative reaction time in seconds");
        if (key == "YELLOW_NORMAL_DECELERATION" && number <= 0)
            invalid("a positive deceleration magnitude in m/s^2");
        if (key == "LANE_LOOKAHEAD_GAP_SECONDS" && number < 0)
            invalid("a nonnegative lane-change gap wait in seconds");
        if (key == "EV_CHARGING_TRIGGER_SOC" && (number <= 0 || number > 1))
            invalid("a charging search trigger in (0,1]");
        if (key == "EV_ACTION_TERMINAL_SOC" && (number < 0 || number > 1))
            invalid("a terminal SOC in [0,1]");
        if ((key == "EV_ACTION_YEN_PER_SECOND" || key == "EV_ACTION_SHORTFALL_YEN_PER_KWH"
             || key == "EV_ACTION_ACTIVITY_SECONDS") && number < 0)
            invalid("a nonnegative price or duration");
        if (key.find("CS_QUANTITY_") == 0 && number < 0)
            invalid("a nonnegative charging parameter");
        if ((key == "CS_QUANTITY_TARGET_SOC" || key == "CS_QUANTITY_FINAL_SOC") && number > 1)
            invalid("a state of charge in [0,1]");
        if (key == "RUN_INFO_INTERVAL_MS"
            && (number < 0 || number > numeric_limits<ulint>::max() || trunc(number) != number))
        {
            invalid("an integer interval in ms from 0 to " + to_string(numeric_limits<ulint>::max()));
        }
        if (key == "CS_LOGIT_TEMPERATURE" && number <= 0)
            invalid("a positive temperature in generalized cost units");
        if ((key == "CS_WAIT_OBSERVATION_INTERVAL_MS" || key == "CS_WAIT_DELIVERY_DELAY_MS"
             || key == "CS_WAIT_MAX_AGE_MS" || key == "CS_RESELECT_PERIOD_MS"
             || key == "CS_RESELECT_MIN_INTERVAL_MS" || key == "CS_SWITCH_MIN_INTERVAL_MS"
             || key == "CS_DEFER_MAX_MS")
            && (number < 0 || number > numeric_limits<ulint>::max() || trunc(number) != number))
            invalid("a nonnegative integer millisecond duration in range");
        if (key == "CS_WAIT_FALLBACK_SECONDS" && number < 0)
            invalid("a nonnegative fallback time in seconds");
        if (key == "CS_SWITCH_MIN_GAIN" && number < 0)
            invalid("a nonnegative improvement in generalized cost units");
        if (key == "NUM_THREAD" && (number < 0 || number > numeric_limits<int>::max()
                                   || trunc(number) != number))
            invalid("a nonnegative integer thread count");
        if (key == "DRIVER_HEADWAY_SPREAD_S") headwaySource = source;
        gv->resetNumeric(key, number);
    }
    fin.close();
    // 項目順に依存しない相互検査 / Check relationships after all assignments.
    const auto& lc = gv->laneChange();
    if (lc.sync > lc.coop || lc.minHeadwayS > lc.normalHeadwayS
        || gv->getNumeric("DRIVER_HEADWAY_SPREAD_S") > lc.normalHeadwayS - lc.minHeadwayS + 1e-12)
    {
        cerr << "ERROR: " << fname
             << " requires LMRS_SYNC <= LMRS_COOP and LMRS_MIN_HEADWAY_S + "
             << "DRIVER_HEADWAY_SPREAD_S <= LMRS_MAX_HEADWAY_S " << headwaySource << endl;
        exit(EXIT_FAILURE);
    }
    if (gv->getFlag("FLAG_COMPARE_CHARGING_ACTIONS")
        && !gv->getFlag("FLAG_CHECK_EV_ROUTE_ENERGY"))
    {
        cerr << "ERROR: FLAG_COMPARE_CHARGING_ACTIONS requires FLAG_CHECK_EV_ROUTE_ENERGY"
             << endl;
        exit(EXIT_FAILURE);
    }

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

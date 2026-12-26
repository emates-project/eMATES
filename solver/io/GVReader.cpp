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
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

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

    size_t lineNumber = 0;
    string line;
    while (getline(fin, line))
    {
        ++lineNumber;
        getAdjustString(&line);
        if (line.empty()) continue;
        vector<string> tokens;
        getTokens(&tokens, line, '=');
        if (!tokens.empty() && (tokens[0] == ordinary || tokens[0] == receiver))
        {
            const auto pos = line.find('=');
            const string value = pos == string::npos ? "" : line.substr(pos + 1);
            VehicleEVActor::configureStrategy(
                tokens[0] == receiver, value,
                fname + ":" + to_string(lineNumber) + ": " + tokens[0]);
            gv->resetString(tokens[0], value);
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        // 充電口の構築前に配列長を検証する。各配列の先頭は現在の値。
        // Slot zero holds the current value in every charger array.
        if (!tokens.empty() && tokens[0] == "EV_COMM_PREDICTION_TIME_SLOT")
        {
            const char* value = tokens.size() == 2 ? tokens[1].c_str() : "";
            char* end;
            const double slots = std::strtod(value, &end);
            if (end == value || *end || !std::isfinite(slots) || slots < 1
                || slots > std::numeric_limits<int>::max() || std::trunc(slots) != slots)
            {
                cerr << "ERROR: " << fname << ": " << line
                     << " - expected a positive integer in [1, "
                     << std::numeric_limits<int>::max() << "]" << endl;
                exit(EXIT_FAILURE);
            }
            gv->resetNumeric(tokens[0], slots);
            continue;
        }
        if (!tokens.empty() && tokens[0] == "EV_ROUTING_RESERVE_SOC")
        {
            const char* value = tokens.size() == 2 ? tokens[1].c_str() : "";
            char* end;
            const double reserve = std::strtod(value, &end);
            if (end == value || *end || !std::isfinite(reserve) || reserve < 0 || reserve > 1)
            {
                cerr << "ERROR: EV_ROUTING_RESERVE_SOC must be in [0,1] - " << line << endl;
                exit(EXIT_FAILURE);
            }
            gv->resetNumeric(tokens[0], reserve);
            continue;
        }
        if (tokens.size() != 2)
        {
            cerr << "WARNING: invalid global variable format - " << line
                 << endl;
            cerr << "format is <key = value>" << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling

        // DIRECTORYは再設定禁止
        // Do not reset DIRECTORY
        if (tokens[0].find("DIRECTORY") != string::npos)
        {
            cerr << "directory name cannot not be reset" << endl;
            continue;
        }

        // MAX_TIME
        if (tokens[0] == "MAX_TIME")
        {
            gv->resetMaxTime(stoul(tokens[1]));
            continue;
        }

        /*
         * 数値を登録する．tokens[1]が数値でなければ，例外処理として
         * isNumeric が false に設定される．
         *
         * Register a numerical value. If tokens[1] is not numeric,
         * isNumeric is set to false as an exception.
         */
        bool isNumeric = true;
        try
        {
            double numeric = stod(tokens[1]);
            gv->resetNumeric(tokens[0], numeric);
        }
        catch (const invalid_argument& e)
        {
            isNumeric = false;
        }

        // 文字列あるいはフラグを登録する
        // Register a string or a flag
        if (!isNumeric)
        {
            string lowerStr = tokens[1];
            transform(
                lowerStr.begin(), lowerStr.end(), lowerStr.begin(),
                ::tolower);
            if (lowerStr == "true" || lowerStr == "false")
            {
                gv->resetFlag(tokens[0], (lowerStr == "true"));
            }
            else
            {
                gv->resetString(tokens[0], tokens[1]);
            }
        }
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

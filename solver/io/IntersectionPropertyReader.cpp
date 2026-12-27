/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file IntersectionPropertyReader.cpp
 */
#include "IntersectionPropertyReader.hpp"
#include "VehicleTypeInput.hpp"
#include "../AppMates.hpp"
#include "../Config.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../RoadMap.hpp"
#include <cassert>
#include <AmuConverter.hpp>

using namespace std;
using namespace amu::converter;

//==============================================================================
bool IntersectionPropertyReader::setTrafficControl()
{
    assert(_roadMap);
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("TRAFFIC_CONTROL_INTERSECTION_FILE");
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

    VehicleRuleInput row(fname);
    while (row.next(fin))
    {
        if (!row.readTrafficControl(3)) continue;

        const auto& tokens = row.fields;
        const bool allowListMode = tokens[3] == "+";
        const string fromInterId = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);
        const string viaInterId = formatId(tokens[1], NUM_FIGURE_FOR_INTERSECTION);
        const string toInterId = formatId(tokens[2], NUM_FIGURE_FOR_INTERSECTION);

        Intersection* from = _roadMap->intersection(fromInterId);
        if (!from)
        {
            cerr << "WARNING: read traffic control - upstream intersection["
                 << fromInterId << "] is not found." << endl;
            continue;
        }

        Intersection* via = _roadMap->intersection(viaInterId);
        if (!via)
        {
            cerr << "WARNING: read traffic control - intersection["
                 << viaInterId << "] is not found." << endl;
            continue;
        }

        Intersection* to = _roadMap->intersection(toInterId);
        if (!to)
        {
            cerr << "WARNING: read traffic control - downstream intersection["
                 << toInterId << "] is not found." << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        for (const auto& type : row.types)
        {
            if (allowListMode)
            {
                via->addAllowedVehicleType(from, to, type);
            }
            else
            {
                via->addDeniedVehicleType(from, to, type);
            }
        }
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

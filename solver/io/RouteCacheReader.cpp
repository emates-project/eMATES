/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RouteCacheReader.cpp
 */
#include "RouteCacheReader.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../RoadMap.hpp"
#include "../RouterBase.hpp"
#include "../RouterManager.hpp"
#include <AmuStringOperator.hpp>
#include <iostream>
#include <fstream>
#include <cassert>
#include <map>
#include <sstream>
#include <typeinfo>

using namespace std;
using amu::string_operator::getAdjustString;
using amu::string_operator::getTokens;

//======================================================================
void RouteCacheReader::readRouteCache(RoadMap* roadMap)
{
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("CACHE_ROUTING_FILE");
    ostringstream ss;
    ss << "read route cache file (" << gv.stripDataDir(fname)
       << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return;
    }
    amu::msg::status(cout, ss.str());

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 第1行で探索器と道路網を照合し、旧形式は1件も登録しない。
    // Check both router and network before registering any entries.
    RouterManager& rm     = AppMates::getRouterManager();
    RouterBase*    router = rm.assignRouter();

    // 1行目の処理
    // Processing line 1
    string str;
    getline(fin, str);
    getAdjustString(&str);
    if (str != router->cacheHeader(*roadMap))
    {
        amu::msg::warn("route cache is invalid for the current format, router, "
                       "road network or CS passage policy. Ignoring this file.");
        fin.close();
        rm.releaseRouter(router);
        return;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 2行目以降は探索器に応じたキー形式で読み込む。
    // Parse subsequent rows using the router's key format.
    int numFinishedLines = 1;
    while (fin.good())
    {
        getline(fin, str);
        numFinishedLines++;
        if (numFinishedLines % 1000 == 0
            && AppMates::getGVManager().getFlag("FLAG_VERBOSE"))
        {
            ostringstream ssm;
            ssm << "import route cache ... processed "
                << numFinishedLines << " lines";
            amu::msg::status(cout, ssm.str());
        }

        getAdjustString(&str);
        if (str.empty())
        {
            continue;
        }
        vector<string> tokens;
        getTokens(&tokens, str, ',');
        bool result = router->generateRouteCache(roadMap, tokens);

        if (!result)
        {
            ostringstream ssw;
            ssw << "invalid line - " << str;
            amu::msg::warn(ssw.str());
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    rm.releaseRouter(router);
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

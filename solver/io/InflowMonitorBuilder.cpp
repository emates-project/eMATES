/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file InflowMonitorBuilder.cpp
 */
#include "InflowMonitorBuilder.hpp"
#include "MonitorInput.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../InflowMonitor.hpp"
#include "../Intersection.hpp"
#include "../ODNode.hpp"
#include <cassert>
#include <sstream>
#include <string>

using namespace std;

//==============================================================================
void InflowMonitorBuilder::buildInflowMonitors(
    RoadMap* roadMap, const MonitorInput& input)
{
    assert(roadMap);
    for (const auto& row : input.inflows)
    {
        const string& id = row.id;
        const string& odNodeId = row.from;
        ODNode* node = dynamic_cast<ODNode*>(roadMap->intersection(odNodeId));
        if (!node)
        {
            ostringstream ssw;
            ssw << "inflow monitor[" << id << "]: OD node[" << odNodeId
                << "] does not exist.";
            amu::msg::warn(ssw.str());
            continue;
        }

        // 流入車両検出器を生成しObjectManagerに追加する
        // Generate inflow vehicle monitor and add it to ObjectManager
        InflowMonitor* ptMonitor = new InflowMonitor(id);
        ptMonitor->setODNode(node);
        ptMonitor->setSection(node->nextSection(0));
        node->setInflowMonitor(ptMonitor);
        AppMates::getObjectManager().addInflowMonitor(ptMonitor);
    }
}


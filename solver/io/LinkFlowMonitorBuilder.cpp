/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file LinkFlowMonitorBuilder.cpp
 */
#include "LinkFlowMonitorBuilder.hpp"
#include "MonitorInput.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../LinkFlowMonitor.hpp"
#include <cassert>
#include <sstream>
#include <string>

using namespace std;

//==============================================================================
void LinkFlowMonitorBuilder::buildLinkFlowMonitors(
    RoadMap* roadMap, const MonitorInput& input)
{
    assert(roadMap);
    for (const auto& row : input.links)
    {
        const string& id = row.id;
        const string sectionId = row.sectionId();
        const bool   isUp      = row.isUp();
        Section* section = roadMap->section(sectionId);
        if (!section)
        {
            ostringstream ssw;
            ssw << "link travel monitor[" << id << "] - section[" << sectionId
                << "] does not exist.";
            amu::msg::warn(ssw.str());
            continue;
        }

        // リンク旅行時間観測器を生成しObjectManagerに追加する
        // Generate link travel time monitor and add it to ObjectManager
        LinkFlowMonitor* ptMonitor = new LinkFlowMonitor(id);
        ptMonitor->setSection(section);
        ptMonitor->setIsUp(isUp);
        section->setLinkFlowMonitor(isUp, ptMonitor);
        AppMates::getObjectManager().addLinkFlowMonitor(ptMonitor);
    }
}

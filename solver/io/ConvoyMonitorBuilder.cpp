/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file ConvoyMonitorBuilder.cpp
 */
#include "ConvoyMonitorBuilder.hpp"
#include "MonitorInput.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../ConvoyMonitor.hpp"
#ifdef INCLUDE_TRAMS
#include "../tram/TramLaneInSection.hpp"
#endif //INCLUDE_TRAMS
#include <cassert>
#include <sstream>
#include <string>

using namespace std;

//==============================================================================
void ConvoyMonitorBuilder::buildConvoyMonitors(
    RoadMap* roadMap, const MonitorInput& input)
{
    assert(roadMap);
    for (const auto& row : input.convoys)
    {
        const string& id = row.id;
        const string sectionId = row.sectionId();
        const bool   isUp      = row.isUp();
        Section* section = roadMap->section(sectionId);
        if (!section)
        {
            ostringstream ssw;
            ssw << "convoy monitor[" << id << "] - section[" << sectionId
                << "] does not exist.";
            amu::msg::warn(ssw.str());
            continue;
        }

        // 車列観測器を生成しObjectManagerに追加する
        // Generate vehicle convoy monitor and add it to ObjectManager
        ConvoyMonitor* ptMonitor = new ConvoyMonitor(id);
        ptMonitor->setSection(section);
        ptMonitor->setIsUp(isUp);
        for (auto itr : section->lanesWithDirection(isUp))
        {
#ifdef INCLUDE_TRAMS
            // 路面電車レーンは観測対象としない
            // Ignore tram lanes
            if (dynamic_cast<TramLaneInSection*>(const_cast<Lane*>(itr)))
            {
                continue;
            }
#endif //INCLUDE_TRAMS
            ptMonitor->addMonitoredLane(const_cast<Lane*>(itr));
        }
        AppMates::getObjectManager().addConvoyMonitor(ptMonitor);
    }
}

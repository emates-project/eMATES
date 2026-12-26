/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file TrafficCounterReader.cpp
 */
#include "TrafficCounterBuilder.hpp"
#include "MonitorInput.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../TrafficCounter.hpp"
#include <cmath>
#include <cassert>
#include <sstream>
#include <string>

using namespace std;

//==============================================================================
void TrafficCounterBuilder::buildTrafficCounters(
    RoadMap* roadMap, const MonitorInput& input)
{
    assert(roadMap);
    for (const auto& row : input.counters)
    {
        const string& id = row.id;
        const string sectionId = row.sectionId();
        const bool   isUp      = row.isUp();
        const double distance  = stod(row.distance);
        Section* section = roadMap->section(sectionId);
        if (!section)
        {
            ostringstream ssw;
            ssw << "traffic counter[" << id << "]: section[" << sectionId
                << "] does not exist.";
            amu::msg::warn(ssw.str());
            continue;
        }
        if (fabs(distance) > section->length())
        {
            ostringstream ssw;
            ssw << "traffic counter[" << id << "]: " << "distance(" << distance
                << ") is too large for section[" << sectionId << "]";
            amu::msg::warn(ssw.str());
            continue;
        }

        // 車両感知器を生成しObjectManagerに追加する
        // Generate traffic counter and add it to ObjectManager
        TrafficCounter* ptCounter = new TrafficCounter(id);
        if (!(AppMates::getObjectManager().addTrafficCounter(ptCounter)))
        {
            continue;
        }
        ptCounter->setPosition(section, isUp, distance, row.interval);
    }
}

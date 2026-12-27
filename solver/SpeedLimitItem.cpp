/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file SpeedLimitItem.cpp
 */
#include "SpeedLimitItem.hpp"
#include "AppMates.hpp"
#include "Intersection.hpp"
#include "ScheduleManager.hpp"
#include "Section.hpp"
#include <sstream>
#include <typeinfo>

using namespace std;

//==============================================================================
SpeedLimitItem::SpeedLimitItem(
    ulint time, Section* section, bool isUp, double speedLimit)
    : _time(time), _section(section), _isUp(isUp), _speedLimit(speedLimit)
{
    _className = typeid(this).name();

    ostringstream oss;
    string        up = (isUp ? "U" : "D");
    oss << "section[" << section->id() + "](" << up + "), " << _speedLimit
        << "[km/h]";
    _contents = oss.str();
}

//==============================================================================
void SpeedLimitItem::activate()
{
    // 単路部の属性を更新する
    // Update section property
    _section->setSpeedLimit(_isUp, _speedLimit);

    AppMates::getScheduleManager().requestLinkFlowObservation(_section->intersection(_isUp));
}

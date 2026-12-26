/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file LinkFlowMonitorBuilder.hpp
 */
#ifndef __LINK_FLOW_MONITOR_BUILDER_HPP__
#define __LINK_FLOW_MONITOR_BUILDER_HPP__
#include "../RoadMap.hpp"

struct MonitorInput;

//######################################################################
/**
 * @~japanese 検証済みの設定からリンク旅行時間観測器を生成する
 * @~english  Build link travel time monitors from validated definitions
 * @~ @ingroup Initialization IO Monitoring
 */
class LinkFlowMonitorBuilder
{
public:
    LinkFlowMonitorBuilder() {}
    ~LinkFlowMonitorBuilder() {}

    /**
     * @~japanese 検証済みの設定からリンク旅行時間観測器を生成する
     * @~english  Build link travel time monitors from validated definitions
     */
    void buildLinkFlowMonitors(RoadMap* roadMap, const MonitorInput& input);
};

#endif //__LINK_FLOW_MONITOR_BUILDER_HPP__

/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file InflowMonitorBuilder.hpp
 */
#ifndef __INFLOW_MONITOR_BUILDER_HPP__
#define __INFLOW_MONITOR_BUILDER_HPP__
#include "../RoadMap.hpp"

struct MonitorInput;

//##############################################################################
/**
 * @~japanese 検証済みの設定から流入車両検出器を生成する
 * @~english  Build inflow vehicle monitors from validated definitions
 * @~ @ingroup Initialization IO Monitoring
 */
class InflowMonitorBuilder
{
public:
    InflowMonitorBuilder() {};
    ~InflowMonitorBuilder() {};

    /**
     * @~japanese 検証済みの設定から流入車両検出器を生成する
     * @~english  Build inflow vehicle monitors from validated definitions
     */
    void buildInflowMonitors(RoadMap* roadMap, const MonitorInput& input);
};

#endif //__INFLOW_MONITOR_BUILDER_HPP__

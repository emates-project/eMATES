/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file ConvoyMonitorReader.hpp
 */
#ifndef __CONVOY_MONITOR_BUILDER_HPP__
#define __CONVOY_MONITOR_BUILDER_HPP__
#include "../RoadMap.hpp"

struct MonitorInput;

//######################################################################
/**
 * @~japanese 検証済みの設定から車列観測器を生成する
 * @~english  Build vehicle convoy monitors from validated definitions
 * @~ @ingroup Initialization IO Monitoring
 */
class ConvoyMonitorBuilder
{
public:
    ConvoyMonitorBuilder() {};
    ~ConvoyMonitorBuilder() {};

    /**
     * @~japanese 検証済みの設定から車列観測器を生成する
     * @~english  Build vehicle convoy monitors from validated definitions
     */
    void buildConvoyMonitors(RoadMap* roadMap, const MonitorInput& input);
};

#endif //__CONVOY_MONITOR_BUILDER_HPP__

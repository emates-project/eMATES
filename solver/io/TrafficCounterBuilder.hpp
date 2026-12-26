/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file TrafficCounterBuilder.hpp
 */
#ifndef __TRAFFIC_COUNTER_BUILDER_HPP__
#define __TRAFFIC_COUNTER_BUILDER_HPP__
#include "../RoadMap.hpp"

struct MonitorInput;

//######################################################################
/**
 * @~japanese 検証済みの設定から車両感知器を生成する
 * @~english  Build traffic counters from validated definitions
 * @~ @ingroup Initialization IO Monitoring
 */
class TrafficCounterBuilder
{
public:
    TrafficCounterBuilder() {};
    ~TrafficCounterBuilder() {};

    /**
     * @~japanese 検証済みの設定から車両感知器を生成する
     * @~english  Build traffic counters from validated definitions
     */
    void buildTrafficCounters(RoadMap* roadMap, const MonitorInput& input);
};

#endif //__TRAFFIC_COUNTER_BUILDER_HPP__

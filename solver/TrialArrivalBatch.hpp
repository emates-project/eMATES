/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include "RouterAStar.hpp"
#include <cfloat>
#include <unordered_map>
#include <vector>

// 車両が1回のCS選択中に所有する。探索器の返却前に共有を終える。
// Vehicle-owned for one decision. Never available to the next router user.
class TrialArrivalBatch
{
    friend class VehicleEV;
    friend class RouterBase;
    friend class RouterAStar;
    TrialArrivalBatch() = default;
    TrialArrivalBatch(const TrialArrivalBatch&) = delete;
    TrialArrivalBatch& operator=(const TrialArrivalBatch&) = delete;

    struct Successor
    {
        const RoutingLink* link;
        RouterAStar::NodeStatusAStar* next;
        double cost;
        double distance;
    };
    struct Expansion
    {
        double cost;
        double distance;
        unsigned long long draws;
        std::vector<Successor> successors;
    };
    struct Arrival
    {
        std::vector<RoutingNode*> nodes;
        double cost = DBL_MAX; // 到達不能 / unreachable
    };
    std::unordered_map<const RoutingNode*, Expansion> expanded;
    std::unordered_map<const Intersection*, Arrival> stations;
    bool deterministic = true;
};

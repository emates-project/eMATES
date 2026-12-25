/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_ROUTE_CACHE_FORMAT_HPP
#define EMATES_ROUTE_CACHE_FORMAT_HPP
#include <string>
#include <vector>

class RoadMap;

namespace route_cache
{
    enum class Key { Base, Hierarchy };
    std::string header(const char* router, const RoadMap& roadMap);
    bool registerRow(const RoadMap& roadMap, const std::vector<std::string>& tokens, Key key);
}
#endif

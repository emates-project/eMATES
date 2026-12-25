/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#include "RouteCacheFormat.hpp"
#include "CSNodeFast.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "PreferredNetworkRank.hpp"
#include "RoadMap.hpp"
#include "RouteCacheContainer.hpp"
#include "RouteKeyHierarchy.hpp"
#include "Section.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <unordered_map>

using namespace std;

namespace
{
    // ポインタ値や読込み順には依存しない。
    // Order objects by ID, independently of file order or memory layout.
    template <class T>
    vector<const T*> byId(const unordered_map<string, T*>& objects)
    {
        vector<const T*> result;
        result.reserve(objects.size());
        for (const auto& item : objects)
        {
            result.push_back(item.second);
        }
        sort(result.begin(), result.end(),
             [](const T* a, const T* b) { return a->id() < b->id(); });
        return result;
    }

    void appendRule(ostream& out, const VehicleRestriction& rule)
    {
        const bool allow = !rule.allowedVehicleTypes().empty() || rule.deniesAll();
        const auto& types = allow ? rule.allowedVehicleTypes() : rule.deniedVehicleTypes();
        vector<string> ids;
        for (const auto& type : types)
        {
            ids.push_back(type.toString());
        }
        sort(ids.begin(), ids.end());
        out << (allow ? '+' : '-');
        for (const auto& id : ids)
        {
            out << ',' << id;
        }
    }

    void appendLanes(ostream& out, const LaneBundle& bundle)
    {
        for (const auto* lane : byId(bundle.lanes()))
        {
            out << "|L" << lane->id() << ':' << lane->length();
            vector<string> exits;
            for (const auto* next : lane->nextLanes())
            {
                exits.push_back(next->parent()->id() + "/" + next->id());
            }
            sort(exits.begin(), exits.end());
            for (const auto& id : exits)
            {
                out << ',' << id;
            }
        }
    }

    // 静的な道路網を1要素ずつ照合用の64ビット値に集約する。
    // Stream canonical map records into a non-cryptographic FNV-1a cache key.
    // Omit current signal states, observed travel times and vehicle battery state.
    uint64_t networkId(const RoadMap& roadMap)
    {
        uint64_t value = 14695981039346656037ULL;
        ostringstream row;
        row.imbue(locale::classic());
        row << setprecision(numeric_limits<double>::max_digits10);
        const auto finish = [&]() {
            row << '\n';
            for (unsigned char c : row.str())
            {
                value ^= c;
                value *= 1099511628211ULL;
            }
            row.str("");
        };
        for (const auto* inter : byId(roadMap.intersections()))
        {
            const auto p = inter->center();
            row << "I" << inter->id() << ':' << p.x() << ',' << p.y() << ',' << p.z();
            for (int i = 0; i < inter->numNexts(); ++i)
            {
                row << "|N" << inter->next(i)->id() << ':' << inter->numIn(i)
                    << ',' << inter->numOut(i);
                for (int j = 0; j < inter->numNexts() && inter->numNexts() > 1; ++j)
                {
                    row << "|T" << static_cast<uint32_t>(inter->relativeDirection(i, j))
                        << ',' << inter->length(i, j) << ':';
                    appendRule(row, inter->restriction(i, j));
                }
            }
            appendLanes(row, *inter);
            finish();
        }
        for (const auto* section : byId(roadMap.sections()))
        {
            row << "S" << section->id() << ':' << section->length();
            for (bool up : {false, true})
            {
                row << "|D" << section->intersection(up)->id() << ':';
                appendRule(row, section->restriction(up));
                for (const auto& p : section->routingProbabilities(up))
                {
                    row << "|P" << p.first << ':' << p.second;
                }
            }
            appendLanes(row, *section);
            finish();
        }
        return value;
    }

    template <class T>
    bool readNumber(const string& text, T& value)
    {
        istringstream in(text);
        in.imbue(locale::classic());
        return (in >> value) && in.eof();
    }
}

string route_cache::header(const char* router, const RoadMap& roadMap)
{
    // 旧形式では変更後に短くなった別経路を検出できないため、全行を棄却する。
    // Legacy files cannot detect cheaper alternatives on a changed network.
    ostringstream out;
    out.imbue(locale::classic());
    out << router << "|movements:1|network:1:" << hex << networkId(roadMap) << dec;
    auto stations = roadMap.csNodesFast();
    sort(stations.begin(), stations.end(),
         [](const CSNodeBase* a, const CSNodeBase* b) { return a->id() < b->id(); });
    out << setprecision(numeric_limits<double>::max_digits10);
    for (const auto* station : stations)
    {
        out << "|cs:" << station->id() << ':' << station->allowsPassage()
            << ':' << station->passageMetres() << ':' << station->passageSeconds();
    }
    return out.str();
}

bool route_cache::registerRow(const RoadMap& roadMap, const vector<string>& tokens, Key key)
{
    // 使用回数、車種、希望階層（階層探索のみ）、重み、進入元・起終点、交差点列。
    // Count, type, optional rank, weights, approach/start/goal and at least two stops.
    size_t i = key == Key::Hierarchy ? 3 : 2;
    int count;
    if (tokens.size() < i + VEHICLE_ROUTING_PARAMETER_SIZE + 5
        || !readNumber(tokens[0], count) || count <= 0)
    {
        return false;
    }
    unsigned int category, model;
    const auto dash = tokens[1].find('-');
    if (dash == string::npos || !readNumber(tokens[1].substr(0, dash), category)
        || !readNumber(tokens[1].substr(dash + 1), model))
    {
        return false;
    }
    auto c = static_cast<VehicleCategory>(category);
    const VehicleType type(c, model);
    const int rank = key == Key::Hierarchy ? parsePreferredNetworkRank(tokens[2]) : 1;
    if (!rank || !VehicleType::isValidCategory(c) || type.toString() != tokens[1])
    {
        return false;
    }
    double weights[VEHICLE_ROUTING_PARAMETER_SIZE];
    for (double& weight : weights)
    {
        if (!readNumber(tokens[i++], weight) || !isfinite(weight))
        {
            return false;
        }
    }
    auto* past = roadMap.intersection(tokens[i++]);
    const auto* start = roadMap.intersection(tokens[i++]);
    const auto* goal = roadMap.intersection(tokens[i++]);
    if (!past || !start || !goal || tokens[i] != start->id() || tokens.back() != goal->id())
    {
        return false;
    }

    // キーの進入単路と全ての転向の連続性を確かめてから登録する。
    // Validate the approach, directed connectivity and turns before any registration.
    Route route;
    const Intersection* from = nullptr;
    const Intersection* via = past;
    for (; i < tokens.size(); ++i)
    {
        const auto* next = roadMap.intersection(tokens[i]);
        const auto* section = next ? via->nextSection(next) : nullptr;
        if (!section || !via->numOut(via->direction(next))
            || (from && !via->hasValidPath(from, next))
            || section->entryRestriction(from, via, type))
        {
            return false;
        }
        route.addIntersection(next);
        from = via;
        via = next;
    }
    RouteKeyBase* cacheKey = key == Key::Hierarchy
        ? new RouteKeyHierarchy(type, rank, weights, past, start, goal)
        : new RouteKeyBase(type, weights, past, start, goal);
    past->routeCacheContainer()->addRouteCacheDirectly(cacheKey, route, count);
    return true;
}

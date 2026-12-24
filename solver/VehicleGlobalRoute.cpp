/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleGlobalRoute.cpp
 */
#include "VehicleGlobalRoute.hpp"
#include "Intersection.hpp"
#include <iostream>
#include <algorithm>
#include <cassert>

using namespace std;

//======================================================================
VehicleGlobalRoute::VehicleGlobalRoute()
{
    _route.clearIntersections();
    _lastPassedIntersectionIndex = 0;
    _lastPassedGateIndex         = 0;
    _gates.clear();
    _failedGoals.clear();
    _numRerouting = 0;
}

//======================================================================
void VehicleGlobalRoute::setLastPassedIntersectionIndex(
    const Intersection* prev, const Intersection* curr)
{
    if (!prev || _lastPassedIntersectionIndex < 0)
    {
        setLastPassedIntersectionIndex(curr);
        return;
    }

    const vector<const Intersection*>& intersections = _route.intersections();
    for (unsigned int i = _lastPassedIntersectionIndex + 1;
         i < intersections.size(); i++)
    {
        if (intersections[i - 1] == prev && intersections[i] == curr)
        {
            _lastPassedIntersectionIndex = i;
            break;
        }
    }

    // 必要に応じて最後に通過したゲートのインデックスも更新する
    // Also update index of last passed gate if necessary
    setLastPassedGateIndex(curr);
}

//======================================================================
void VehicleGlobalRoute::setLastPassedIntersectionIndex(
    const Intersection* curr)
{
    const vector<const Intersection*>& intersections = _route.intersections();
    for (unsigned int i = _lastPassedIntersectionIndex + 1;
         i < intersections.size(); i++)
    {
        if (intersections[i] == curr)
        {
            _lastPassedIntersectionIndex = i;
            break;
        }
    }

    // 必要に応じて最後に通過したゲートのインデックスも更新する
    // Also update index of last passed gate if necessary
    setLastPassedGateIndex(curr);
}

//======================================================================
const Intersection* VehicleGlobalRoute::next(
    const Intersection* prev, const Intersection* curr) const
{
    assert(prev && curr);

    unsigned int                       offset;
    const vector<const Intersection*>& intersections = _route.intersections();

    if (_lastPassedIntersectionIndex < 1)
    {
        offset = 0;
    }
    else if (
        _lastPassedIntersectionIndex < static_cast<int>(intersections.size()))
    {
        offset = _lastPassedIntersectionIndex - 1;
    }
    else
    {
        // ここに到達することはないはずだが...
        // Although it should not be reached here...
        offset = 0;
    }

    for (int i = offset; i < static_cast<int>(intersections.size()) - 2; i++)
    {
        if (intersections[i] == prev && intersections[i + 1] == curr)
        {
            return intersections[i + 2];
        }
    }

    return nullptr;
}

//======================================================================
const Intersection* VehicleGlobalRoute::next(const Intersection* curr) const
{
    assert(curr);

    unsigned int                       offset;
    const vector<const Intersection*>& intersections = _route.intersections();

    if (_lastPassedIntersectionIndex < 1)
    {
        offset = 0;
    }
    else if (
        _lastPassedIntersectionIndex < static_cast<int>(intersections.size()))
    {
        offset = _lastPassedIntersectionIndex - 1;
    }
    else
    {
        // 到達することはない
        // Although it should not be reached here
        offset = 0;
    }

    for (unsigned int i = offset; i < intersections.size() - 1; i++)
    {
        if (intersections[i] == curr)
        {
            return intersections[i + 1];
        }
    }

    return nullptr;
}

//======================================================================
vector<const Intersection*> VehicleGlobalRoute::gatesForChargingStop(
    const Intersection* front, const Intersection* target) const
{
    if (!front || _lastPassedGateIndex + 1 >= static_cast<int>(_gates.size()))
    {
        return {};
    }
    auto first = _gates.begin() + _lastPassedGateIndex + 1;
    // 直前の単路から到達する必須経由地は探索起点と兼ねる。
    // The anchor can serve the first waypoint. Keep the final leg for the router.
    if (*first == front && first + 1 != _gates.end())
    {
        ++first;
    }
    vector<const Intersection*> proposal {front};
    // 必須訪問と充電を兼ねる場合も、元の訪問順を保つ。
    // A mandatory visit can also serve as the charging stop, in its original order.
    if (target && target != front && find(first, _gates.end(), target) == _gates.end())
    {
        proposal.push_back(target);
    }
    proposal.insert(proposal.end(), first, _gates.end());
    return proposal;
}

//======================================================================
void VehicleGlobalRoute::setLastPassedGateIndex(const Intersection* gate)
{
    // 先の経由地を偶然通過しても、その手前の必須訪問を飛ばさない。
    // Seeing a later gate early must not skip an outstanding mandatory visit.
    const int next = _lastPassedGateIndex + 1;
    if (next < static_cast<int>(_gates.size()) && _gates[next] == gate)
    {
        _lastPassedGateIndex = next;
    }
}

//======================================================================
void VehicleGlobalRoute::print(std::ostream& out) const
{
    out << "Gate : lastly passed gate index = " << _lastPassedGateIndex << endl;
    int index = 0;
    for (auto itr : _gates)
    {
        out << "\t" << itr->id();
        if (index == _lastPassedGateIndex)
        {
            out << "<<";
        }
        out << endl;
        index++;
    }

    out << "Route: lastly passed intersection index = "
        << _lastPassedIntersectionIndex << endl;
    index = 0;
    for (auto itr : _route.intersections())
    {
        out << "\t" << itr->id();
        if (index == _lastPassedIntersectionIndex)
        {
            out << "<<";
        }
        out << endl;
        index++;
    }
}

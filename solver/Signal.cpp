/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file Signal.cpp
 */
#include "Signal.hpp"
#include "AppMates.hpp"
#include "CustomMessage.hpp"
#include "Intersection.hpp"
#include "TimeManager.hpp"
#include <cassert>
#include <sstream>
#include <string>

#include "TimeManager.hpp"

using namespace std;

//==============================================================================
Signal::Signal(const Intersection* inter) : _id(inter->id()), _inter(inter)
{
    _cycles.clear();
    _currentCycle  = nullptr;
    _previousCycle = nullptr;

    _currentAspect  = nullptr;
    _previousAspect = nullptr;
}

//==============================================================================
Signal::~Signal()
{
    for (auto itr : _cycles)
    {
        delete itr;
    }
    _cycles.clear();
}

//==============================================================================
void Signal::addCycle(SignalCycle* cycle)
{
    _cycles.emplace_back(cycle);
}

//==============================================================================
void Signal::makeCycleSequence()
{
    for (int i = 0; i < _cycles.size() - 1; i++)
    {
        _cycles[i]->setNextCycle(_cycles[i + 1]);
    }
}

//==============================================================================
namespace
{
    // 他方向の現示変更で予測を途切れさせず、表示時間0の現示を除く。
    // Follow this movement through changes on other arms and skip inactive splits.
    ulint arrowEnd(const SignalSplit* split, int dir, RD_t turn, ulint start, ulint end)
    {
        if (!split->aspect().allowsArrow(dir, turn)) return 0;
        auto until = start;
        for (auto* p = split; p && until < end; p = p->nextSplit())
        {
            if (p->duration())
            {
                const auto& aspect = p->aspect();
                if (aspect.mainColor(dir) != SignalColor::MainState::RED) return 0;
                if (!aspect.allowsArrow(dir, turn)) return until;
                until += min(p->duration(), end - until);
            }
            if (p->nextSplit() == split) break;
        }
        return 0;
    }
}

void Signal::setCurrentSplit(const SignalSplit* split, ulint start, ulint end)
{
    const auto* aspect = &split->aspect();
    _yellowEnds.assign(aspect->numDirections(), 0);
    _arrowEnds.assign(aspect->numDirections(), ArrowEnds{});
    _previousAspect = (_currentAspect ? _currentAspect : aspect);
    _currentAspect  = aspect;
    // 歩行者や矢印を含む他の現示をまたいで全赤時間を延長しない。
    // Only the current split counts. Arrows and pedestrian releases end clearance.
    _allRedEnd = start < end ? start + min(split->duration(), end - start) : 0;
    _entryAspects.resize(aspect->numDirections(), nullptr);
    for (int i = 0; i < aspect->numDirections(); ++i)
    {
        const auto walk = aspect->walkerColor(i);
        if (aspect->mainColor(i) != SignalColor::MainState::RED
            || aspect->subColor(i) != SignalColor::SubState::NONE
            || (walk != SignalColor::WalkerState::RED && walk != SignalColor::WalkerState::NONE))
            _allRedEnd = 0;
        if (aspect->mainColor(i) != SignalColor::MainState::YELLOW)
        {
            _entryAspects[i] = aspect;
            if (aspect->mainColor(i) == SignalColor::MainState::RED
                && aspect->subColor(i) != SignalColor::SubState::NONE)
            {
                _arrowEnds[i] = {arrowEnd(split, i, RD::STRAIGHT, start, end),
                                 arrowEnd(split, i, RD::LEFT, start, end),
                                 arrowEnd(split, i, RD::RIGHT, start, end)};
            }
            continue;
        }
        // 表示時間0の現示を除き、同一方向の黄が続く間を合算。
        // Sum adjacent yellows, skipping inactive splits and bounding
        // an all-yellow cycle by the current plan's validity.
        auto& until = _yellowEnds[i];
        until = min(start, end);
        for (auto* p = split; p && until < end; p = p->nextSplit())
        {
            if (p->duration() && p->aspect().mainColor(i) != SignalColor::MainState::YELLOW)
                break;
            until += min(p->duration(), end - until);
            if (p->nextSplit() == split)
            {
                until = end;
                break;
            }
        }
    }
}

//======================================================================
void Signal::print(ostream& out) const
{
    ostringstream oss;
    oss << "signal[" << _id << "]";
    amu::msg::message(out, oss.str());

    for (auto itr : _cycles)
    {
        itr->print(out);
    }
}

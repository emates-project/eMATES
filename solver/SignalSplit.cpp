/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @fle SignalSplit.hpp
 */
#include "SignalSplit.hpp"
#include "AppMates.hpp"
#include "CustomMessage.hpp"
#include "ScheduleManager.hpp"
#include "Signal.hpp"
#include "TimeManager.hpp"
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <typeinfo>

using namespace std;

//==============================================================================
SignalSplit::SignalSplit(
    const Signal* signal, const SignalCycle* cycle, unsigned int id,
    ulint duration)
    : _signal(signal), _cycle(cycle), _splitId(id), _duration(duration)
{
    _nextSplit = nullptr;

    _className = typeid(this).name();
    ostringstream oss;
    oss << "split[" << _signal->id() << ":" << _cycle->id() << ":" << _splitId
        << "] " << _duration;
    _contents = oss.str();
}

//==============================================================================
void SignalSplit::activate()
{
    activateAt(AppMates::getTimeManager().time());
}

//==============================================================================
void SignalSplit::activateAt(ulint scheduledTime)
{
    // 0 msの現示は再予約せず、最大1周で次の有効な現示へ進む。
    // Skip zero-duration splits in at most one loop without requeueing.
    auto* active      = this;
    bool  beginsCycle = (_splitId == 0);
    while (active->_duration == 0)
    {
        active = active->_nextSplit;
        if (active == this)
        {
            cerr << "[ERROR] signal[" << _signal->id()
                 << "]: no positive split in cycle " << _cycle->id() << endl;
            exit(EXIT_FAILURE);
        }
        beginsCycle = beginsCycle || active->_splitId == 0;
    }
    const_cast<Signal*>(_signal)->setCurrentSplit(active, scheduledTime, _cycle->endTime());

    // 計算刻みへの切り上げを次の予約に持ち越さない。
    // Anchor the next split to its nominal start, even on a coarse time grid.
    const ulint end = _cycle->endTime();
    if (scheduledTime < end && active->_duration < end - scheduledTime)
    {
        AppMates::getScheduleManager().addEnvironmentItem(
            scheduledTime + active->_duration, active->_nextSplit);
    }

    /*
     * 最初のスプリットが始まる (1つ前のサイクルが終わった)ときに交通流の
     * 巨視的諸量を更新し経路探索に反映させる．
     *
     * When the first split begins (the previous cycle ends), the macroscopic
     * quantities of traffic flow are updated and reflected in routing.
     */
    // 時刻0の初期値は道路網の構築時に設定される。
    // Road initialization supplies the time-zero estimates.
    if (beginsCycle && AppMates::getTimeManager().time() > 0)
    {
        Intersection* inter
            = const_cast<Intersection*>(_signal->intersection());
        AppMates::getScheduleManager().requestLinkFlowObservation(inter);
    }
}

//==============================================================================
void SignalSplit::print(ostream& out) const
{
    ostringstream oss;
    oss << "split[" << _signal->id() << ":" << _cycle->id() << ":" << _splitId
        << "] " << _duration << " | " << _aspect;
    amu::msg::message(out, oss.str());
}

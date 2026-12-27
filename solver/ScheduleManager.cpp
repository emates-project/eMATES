/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file ScheduleManager.cpp
 */
#include "ScheduleManager.hpp"
#include "AppMates.hpp"
#include "CustomMessage.hpp"
#include "Intersection.hpp"
#include "Lane.hpp"
#include "Section.hpp"
#include "TimeManager.hpp"
#include <iostream>

using namespace std;

//#define SCHEDULE_DEBUG

//==============================================================================
ScheduleManager::ScheduleManager()
{
    _environmentList.clear();
    _className = typeid(this).name();
#ifdef _OPENMP
    omp_init_lock(&_lock);
#endif //_OPENMP
}

//==============================================================================
ScheduleManager::~ScheduleManager()
{
#ifdef _OPENMP
    omp_destroy_lock(&_lock);
#endif //_OPENMP
}

//==============================================================================
void ScheduleManager::addEnvironmentItem(ulint time, ScheduleItemBase* item)
{
    _environmentList.insert(std::make_pair(time, item));
}

//==============================================================================
void ScheduleManager::activateEnvironmentItem()
{
    ulint time = AppMates::getTimeManager().time();
    while (true)
    {
        if (_environmentList.empty())
        {
            break;
        }
        if ((*_environmentList.begin()).first > time)
        {
            break;
        }

        // 現時点で有効なアイテム
        // Currently active item
        const auto event = *_environmentList.begin();
        _environmentList.erase(_environmentList.begin());

#ifdef SCHEDULE_DEBUG
        cout << "Time: " << time << ", ";
        event.second->print(cout);
#endif

        // 同じステップ内に次の現示も到来し得るため、予定時刻順に処理する。
        // Newly scheduled splits may also be due in this step.
        event.second->activateAt(event.first);
    }
}

//==============================================================================
void ScheduleManager::finalizeLinkFlowObservations()
{
    if (_pendingObservations.empty())
    {
        return;
    }

    // 全方向の規制を適用後、各観測区間の集計とリセットを一度だけ行う。
    // Close each window once, after applying all directions' speed changes.
    for (auto* intersection : _pendingObservations)
    {
        intersection->observeLinkFlow();
        intersection->routeCacheContainer()->removeDynamicComponent();
    }
    _pendingObservations.clear();
}

//==============================================================================
void ScheduleManager::print()
{
    amu::msg::title(cout, "Environment List");
    for (auto itr : _environmentList)
    {
        itr.second->print(cout);
    }
}

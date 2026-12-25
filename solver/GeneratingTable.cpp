/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file GeneratingTable.cpp
 */
#include "GeneratingTable.hpp"
#include "AppMates.hpp"
#include "Config.hpp"
#include "RandomNumberGenerator.hpp"
#include "TimeManager.hpp"
#include <algorithm>
#include <fstream>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <sstream>

using namespace std;

//==============================================================================
bool GeneratingTableCell::scheduleNext(bool equalInterval, RandomNumberGenerator& rng)
{
    if (_volume < 1.0e-3 || !isfinite(_volume))
    {
        return false;
    }

    long double next;
    if (equalInterval)
    {
        // 初回は半間隔．累積誤差で境界上の予定がずれないよう行頭から求める．
        // Start at half a gap. Compute from the row origin to preserve exact boundaries.
        long double offset = (_numGeneratedVehicles + 0.5L) * 3600000.0L / _volume;
        // 小数の発生率の表現誤差だけを除く。ステップへの丸めは行わない。
        // Remove only representation noise near an integer ms, not a step's fraction.
        const long double nearest = round(offset);
        if (abs(offset - nearest) <= numeric_limits<double>::epsilon() * offset)
        {
            offset = nearest;
        }
        next = _begin + offset;
    }
    else
    {
        // 一様乱数の両端は間隔が 0 または無限大となるので引き直す．
        // Reject the endpoints of [0, 1] to avoid zero and infinite gaps.
        double u;
        do
        {
            u = rng.uniform();
        } while (u == 0.0 || u == 1.0);
        next = _scheduledTime - log1p(-u) * 3600000.0L / _volume;
    }

    // 丸めずに判定する．実際の生成は予定時刻に達した最初のステップ．
    // Check the unrounded time. Generation runs on the first step reaching it.
    if (next > _end || next <= _scheduledTime)
    {
        return false;
    }
    _scheduledTime = next;
    ++_numGeneratedVehicles;
    return true;
}

//==============================================================================
void GeneratingTable::extractActiveGTCells(
    std::vector<GeneratingTableCell*>& result_cells)
{
    /*
     * _table は適用開始時刻昇順でソートされているので，先頭から調査する
     *
     * The container _table is sorted in ascending order of start time of
     * application, so scan from the head.
     */
    while (_table.size() > 0)
    {
        if (_table.front()->begin() <= AppMates::getTimeManager().time())
        {
            // _table の先頭から要素を取り除き _activatedTable に追加
            // Remove the head of _table and add it to _activatedTable
            GeneratingTableCell* activatedGTCell = _table.front();
            _activatedTable.emplace_back(activatedGTCell);
            result_cells.emplace_back(activatedGTCell);
            _table.pop_front();
        }
        else
        {
            break;
        }
    }
}

//==============================================================================
void GeneratingTable::extractActiveGTCellsAllAtOnce(
    std::vector<GeneratingTableCell*>& result_cells)
{
    while (_table.size() > 0)
    {
        GeneratingTableCell* activatedGTCell = _table.front();
        _activatedTable.emplace_back(activatedGTCell);
        result_cells.emplace_back(activatedGTCell);
        _table.pop_front();
    }
}

//==============================================================================
void GeneratingTable::getValidGTCells(
    const string& id, vector<const GeneratingTableCell*>& result_cells) const
{
    for (auto itr : _table)
    {
        if (itr->origin().compare(id) == 0)
        {
            result_cells.emplace_back(itr);
        }
    }
}

//==============================================================================
const GeneratingTableCell* GeneratingTable::validGTCell(const string& id) const
{
    for (auto itr : _table)
    {
        if (itr->origin().compare(id) == 0)
        {
            return itr;
        }
    }
    return nullptr;
}

//==============================================================================
void GeneratingTable::sortGTCells()
{
    sort(
        _table.begin(), _table.end(),
        [](const GeneratingTableCell* rl, const GeneratingTableCell* rr)
        {
            if (rl->begin() < rr->begin())
            {
                return true;
            }
            else if (rl->begin() > rr->begin())
            {
                return false;
            }
            return (rl->id() < rr->id());
        });
}

//==============================================================================
void GeneratingTable::print(ostream& out) const
{
    out << "Table Unused:" << endl;
    for (auto itr : _table)
    {
        itr->print(out);
    }
    out << "Table Activated:" << endl;
    for (auto itr : _activatedTable)
    {
        itr->print(out);
    }
}

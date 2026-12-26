/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file SignalBuilder.cpp
 */
#include "SignalBuilder.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../FileManager.hpp"
#include "../Intersection.hpp"
#include "../RoadMap.hpp"
#include "../Signal.hpp"
#include "../SignalCycle.hpp"
#include "../SignalSplit.hpp"
#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>
#include <cassert>
#include <cstdlib>
#include <sstream>

using namespace std;
using namespace amu::converter;
using namespace amu::string_operator;

namespace
{
// コメントと空行を除き、診断には元の行番号を使う。
// Skip comments and blank lines, preserving physical line numbers.
bool readSignalRow(istream& input, size_t& lineNumber, vector<string>& fields)
{
    fields.clear();
    string line;
    while (getline(input, line))
    {
        ++lineNumber;
        getSubstantialString(&line, '#');
        istringstream row(line);
        string        field;
        while (row >> field)
        {
            fields.push_back(field);
        }
        if (!fields.empty())
        {
            return true;
        }
    }
    return false;
}

bool readUnsigned(const string& field, ulint& value)
{
    if (field.find_first_not_of("0123456789") != string::npos)
    {
        return false;
    }
    istringstream input(field);
    return (input >> value) && input.eof();
}

// SignalColor の灯火符号のみ受け付け、内部用の DUMMY は除外する。
// Accept only SignalColor lamp codes, excluding the internal DUMMY values.
bool validLamp(size_t column, ulint value)
{
    switch (column % 3)
    {
    case 0: // 主灯火 / Main
        return value >= 1 && value <= 5;
    case 1: // 矢印 / Arrow
        return value <= 3 || value == 12 || value == 13 || value == 23
            || value == 123;
    default: // 歩行者 / Pedestrian
        return value <= 3;
    }
}

[[noreturn]] void invalidSignal(
    const Signal* signal, const string& file, size_t line, const string& reason)
{
    cerr << "[ERROR] " << file << ":" << line << ": signal[" << signal->id()
         << "]: " << reason << endl;
    exit(EXIT_FAILURE);
}
}

//==============================================================================
bool SignalBuilder::buildSignals(RoadMap* roadMap)
{
    // FLAG_INPUT_SIGNAL が false の場合はすべての信号を設置しない
    // Any signals are not installed if FLAG_INPUT_SIGNAL is false.
    if (!(AppMates::getGVManager().getFlag("FLAG_INPUT_SIGNAL")))
    {
        for (auto itr_i : roadMap->intersections())
        {
            roadMap->addUnsignalizedIntersection(itr_i.second);
        }
        return true;
    }

    assert(roadMap);

    // 信号機を設定しない交差点
    // Unsignalized intersections
    _readUnsignalizedIntersectionFile(roadMap);

    for (auto itr_i : roadMap->intersections())
    {
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 次数1の交差点（ODノード）には信号機を設置しない
        // Not install traffic light at intersections of degree 1
        if (itr_i.second->numNexts() == 1)
        {
            roadMap->addUnsignalizedIntersection(itr_i.second);
            continue;
        }

        /*
         * 次数2であり，かつ現示パターン定義ファイルのない交差点には信号機を
         * 設置しない
         *
         * Mot install traffic lights at intersections that are degree 2 and
         * have no aspect pattern definition file.
         */
        else if (
            itr_i.second->numNexts() == 2
            && !(FileManager::exists(_aspectFileName(itr_i.second->id()))))
        {
            roadMap->addUnsignalizedIntersection(itr_i.second);
            continue;
        }

        /*
         * 無信号交差点として登録されていたら信号機を設置しない
         *
         * Not install traffic light at the intersection which is registered as
         * an unsignalized intersection.
         */
        auto itr_u = find(
            _unsignalizedIntersections.begin(),
            _unsignalizedIntersections.end(), itr_i.second);
        if (itr_u != _unsignalizedIntersections.end())
        {
            roadMap->addUnsignalizedIntersection(itr_i.second);
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        Signal* tmpSignal = _buildSignal(itr_i.second);
        tmpSignal->cycle(0)->activate();

        // RoadMapと該当する交差点に登録する
        // Register to RoadMap and corresponding intersection
        roadMap->addSignal(tmpSignal);
        itr_i.second->setSignal(tmpSignal);

        // サブセクションに登録する
        // Register to Subsection
        for (auto itr_s : itr_i.second->subLaneBundles())
        {
            if (itr_s.second->type() == SubsectionType::Crosswalk)
            {
                int dir = itr_i.second->direction(itr_s.second);
                if (dir != -1)
                {
                    itr_s.second->attachSignal(tmpSignal, dir);
                }
            }
        }
    }

    return true;
}

//==============================================================================
void SignalBuilder::_readUnsignalizedIntersectionFile(RoadMap* roadMap)
{
    assert(roadMap);
    GVManager& gv    = AppMates::getGVManager();
    string     fname = gv.getString("UNSIGNALIZED_INTERSECTION_FILE");

    ostringstream ss;
    ss << "read unsignalized intersection file (" << gv.stripDataDir(fname)
       << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return;
    }
    amu::msg::status(cout, ss.str());

    while (fin.good())
    {
        string         line;
        vector<string> tokens;
        if (!getTokens(&fin, &line, &tokens, ','))
        {
            break;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() != 1)
        {
            ostringstream ssw;
            ssw << "invalid unsignalized intersection file format - " << line;
            amu::msg::warn(ssw.str());
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        string id = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);

        Intersection* inter = roadMap->intersection(id);
        if (!inter)
        {
            ostringstream ssw;
            ssw << "intersection[" << id << "] are not found.";
            amu::msg::warn(ssw.str());
            continue;
        }
        _unsignalizedIntersections.emplace_back(inter);
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

//==============================================================================
Signal* SignalBuilder::_buildSignal(const Intersection* inter)
{
    assert(inter);
    Signal* signal = new Signal(inter);

    // ファイルからデータを読み込んで信号機に設定する
    // Load data from file and set to traffic light
    _setCycles(signal);
    _setAspectSet(signal);

    return signal;
}

//==============================================================================
void SignalBuilder::_setCycles(Signal* signal) const
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // ファイルを開く
    // Open file
    string   fname = _cycleFileName(signal->id());
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        // 入力ファイルが見つからない場合はデフォルトのファイルを開く
        // Open default file if input file not found
        fname = _defaultCycleFileName();
        fin.clear();
        fin.open(fname.c_str(), ios::in);
        if (!fin)
        {
            cerr << "[ERROR] Default timing file not found - " << fname << endl;
            exit(EXIT_FAILURE);
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // ファイルの行の処理
    // File line processing
    size_t         lineNumber = 0;
    unsigned int   cycleId    = 0;
    vector<string> fields;
    while (readSignalRow(fin, lineNumber, fields))
    {
        if (fields.size() < 4)
        {
            invalidSignal(
                signal, fname, lineNumber, "expected begin end cycle split...");
        }
        vector<ulint> times(fields.size());
        for (size_t i = 0; i < fields.size(); ++i)
        {
            if (!readUnsigned(fields[i], times[i]))
            {
                invalidSignal(
                    signal, fname, lineNumber,
                    "invalid time [ms] in column " + to_string(i + 1));
            }
        }
        if (times[2] == 0)
        {
            invalidSignal(signal, fname, lineNumber, "cycle must be positive");
        }

        // 合計の桁あふれを避け、1周で必ず時刻が進むことを確認する。
        // Check progress over one loop without overflowing the split sum.
        uint64_t sum = 0;
        for (size_t i = 3; i < times.size(); ++i)
        {
            sum += times[i];
        }
        if (sum != times[2])
        {
            invalidSignal(
                signal, fname, lineNumber,
                "split sum " + to_string(sum) + " differs from cycle "
                    + to_string(times[2]));
        }

        auto* cycle = new SignalCycle(signal, cycleId++, times[0], times[1]);
        for (size_t i = 3; i < times.size(); ++i)
        {
            cycle->addSplit(new SignalSplit(signal, cycle, i - 3, times[i]));
        }
        cycle->makeSplitLoop();
        signal->addCycle(cycle);
    }
    if (cycleId == 0)
    {
        invalidSignal(signal, fname, lineNumber + 1, "missing timing plan");
    }
    fin.close();

    signal->makeCycleSequence();
}

//==============================================================================
void SignalBuilder::_setAspectSet(Signal* signal) const
{
    /*
     * .msaファイルのカラム数
     *   各方向にメイン，サブ，歩行者の3つの状態があるので，カラム数は隣接する
     *   交差点の数の3倍
     *
     * The number of columns in the .msa file
     *   There are 3 states in each direction (main, sub, pedestrian), so the
     *   number of columns is three times the number of adjacent intersections.
     */
    const int    numSides = signal->intersection()->numNexts();
    const size_t numCols  = numSides * 3;

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // ファイルを開いて1行目に書かれた行数を読む
    // Open file and read the number of lines written in the first line.
    string   fname = _aspectFileName(signal->id());
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        // 入力ファイルが見つからない場合はデフォルトのファイルを開く
        // Open default file if input file not found
        fname = _defaultAspectFileName(numSides);
        fin.clear();
        fin.open(fname.c_str(), ios::in);
        if (!fin)
        {
            cerr << "[ERROR] Default aspect file not found - " << fname << endl;
            exit(EXIT_FAILURE);
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 全時間帯で共通の表を使用するため、各時間帯の分割数と照合する。
    // The table is shared, so check its size against every timing plan.
    auto planName = [](const SignalCycle* cycle) {
        return "plan " + to_string(cycle->id()) + " ["
            + to_string(cycle->beginTime()) + ", "
            + to_string(cycle->endTime()) + ") ms: ";
    };
    const string   firstPlan  = planName(signal->cycle(0));
    size_t         lineNumber = 0;
    vector<string> fields;
    ulint          count;
    if (!readSignalRow(fin, lineNumber, fields))
    {
        invalidSignal(
            signal, fname, lineNumber + 1, firstPlan + "missing aspect count");
    }
    if (fields.size() != 1 || !readUnsigned(fields[0], count) || count == 0)
    {
        invalidSignal(
            signal, fname, lineNumber, firstPlan + "invalid aspect count");
    }
    for (auto* cycle : signal->cycles())
    {
        if (count != cycle->numSplits())
        {
            invalidSignal(
                signal, fname, lineNumber,
                planName(cycle) + "aspect count " + to_string(count)
                    + " differs from split count " + to_string(cycle->numSplits()));
        }
    }

    vector<vector<SignalAspect::State>> rows;
    vector<ulint>                       values(numCols);
    while (readSignalRow(fin, lineNumber, fields))
    {
        if (rows.size() >= count)
        {
            invalidSignal(
                signal, fname, lineNumber, firstPlan + "extra aspect row");
        }
        if (fields.size() != numCols)
        {
            invalidSignal(
                signal, fname, lineNumber,
                firstPlan + "expected " + to_string(numCols) + " columns, got "
                    + to_string(fields.size()));
        }
        for (size_t i = 0; i < numCols; ++i)
        {
            if (!readUnsigned(fields[i], values[i]) || !validLamp(i, values[i]))
            {
                invalidSignal(
                    signal, fname, lineNumber,
                    firstPlan + "invalid lamp code '" + fields[i]
                        + "' in column " + to_string(i + 1));
            }
        }
        rows.emplace_back();
        for (size_t i = 0; i < numCols; i += 3)
        {
            SignalAspect::State state;
            state.main = static_cast<SignalColor::MainState>(values[i]);
            state.sub  = static_cast<SignalColor::SubState>(values[i + 1]);
            state.walker
                = static_cast<SignalColor::WalkerState>(values[i + 2]);
            rows.back().push_back(state);
        }
    }
    if (rows.size() != count)
    {
        invalidSignal(
            signal, fname, lineNumber + 1,
            firstPlan + "missing aspect row " + to_string(rows.size() + 1));
    }

    // 全行の検証が完了してから適用する。
    // Assign states only after validating the entire table.
    for (auto* cycle : signal->cycles())
    {
        for (ulint i = 0; i < count; ++i)
        {
            cycle->split(i)->setAspectStates(rows[i]);
        }
    }
}

//==============================================================================
string SignalBuilder::_cycleFileName(const string& id) const
{
    string defaultPath
        = AppMates::getGVManager().getString("SIGNAL_CONTROL_DIRECTORY");
    string extension
        = AppMates::getGVManager().getString("CONTROL_FILE_EXTENSION");
    return defaultPath + id + extension;
}

//==============================================================================
string SignalBuilder::_defaultCycleFileName() const
{
    string defaultPath
        = AppMates::getGVManager().getString("SIGNAL_CONTROL_DIRECTORY");
    string extension
        = AppMates::getGVManager().getString("CONTROL_FILE_EXTENSION");
    string defaultFilename
        = AppMates::getGVManager().getString("SIGNAL_CONTROL_FILE_DEFAULT");
    return defaultPath + defaultFilename + extension;
}

//==============================================================================
string SignalBuilder::_aspectFileName(const string& id) const
{
    string defaultPath
        = AppMates::getGVManager().getString("SIGNAL_CONTROL_DIRECTORY");
    string aspectExtension
        = AppMates::getGVManager().getString("ASPECT_FILE_EXTENSION");
    return defaultPath + id + aspectExtension;
}

//==============================================================================
string SignalBuilder::_defaultAspectFileName(int numSides) const
{
    string defaultPath
        = AppMates::getGVManager().getString("SIGNAL_CONTROL_DIRECTORY");
    string defaultAspectPrefix = AppMates::getGVManager().getString(
        "SIGNAL_ASPECT_FILE_DEFAULT_PREFIX");
    string aspectExtension
        = AppMates::getGVManager().getString("ASPECT_FILE_EXTENSION");
    return defaultPath + defaultAspectPrefix + to_string(numSides)
        + aspectExtension;
}

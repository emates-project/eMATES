/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file IntersectionBuildDirector.cpp
 */
#include "IntersectionBuildDirector.hpp"
#include "IntersectionBuilder.hpp"
#include "LaneBundleBuilder.hpp"
#include "ODNodeBuilder.hpp"
#include "CSNodeFastBuilder.hpp"
#include "CSNodeNormalBuilder.hpp"
#include "RoadMapBuilder.hpp"
#include "../AppMates.hpp"
#include "../Config.hpp"
#include "../CSNodeFast.hpp"
#include "../CSNodeNormal.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../ODNode.hpp"
#include "../Section.hpp"
#include "../CSNodeBase.hpp"
#ifdef INCLUDE_PEDESTRIANS
#include "../ped/Zebra.hpp"
#endif //INCLUDE_PEDESTRIANS
#include <AmuConverter.hpp>
#include <AmuPoint.hpp>
#include <AmuStringOperator.hpp>
#include <AmuVector.hpp>
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <typeinfo>
#include <vector>

using namespace std;
using namespace amu::converter;
using namespace amu::geometry;
using namespace amu::math;
using namespace amu::string_operator;

//#define IB_DEBUG

namespace
{
    using PassagePolicy = CSNodeBase::PassagePolicy;

    // コメント行・空行も含むファイル上の行番号を保持する。
    // Count physical lines, including comments and blank lines.
    bool readMapRow(ifstream& input, size_t& number, string& line,
                    vector<string>& tokens)
    {
        while (getline(input, line))
        {
            ++number;
            getAdjustString(&line);
            if (!line.empty())
            {
                getTokens(&tokens, line, ',');
                return true;
            }
        }
        return false;
    }

    bool coordinate(const string& token, double& value)
    {
        try
        {
            size_t end;
            value = stod(token, &end);
            return end == token.size() && isfinite(value);
        }
        catch (const logic_error&)
        {
            return false;
        }
    }

    [[noreturn]] void invalidCS(size_t line, const string& id, const string& reason)
    {
        cerr << "ERROR: invalid CS list format in "
             << AppMates::getGVManager().getString("CS_LIST_FILE")
             << " line " << line << " CS[" << (id.empty() ? "?" : id)
             << "]: " << reason << endl;
        exit(EXIT_FAILURE);
    }

    double nonnegativeValue(const string& token)
    {
        size_t end;
        const double value = stod(token, &end);
        if (end != token.size() || !isfinite(value) || value < 0)
        {
            throw invalid_argument("invalid CS value");
        }
        return value;
    }
}

//==============================================================================
bool IntersectionBuildDirector::buildIntersections()
{
    assert(_roadMap);

    /*
     * 交差点を生成し，隣接交差点を設定し，座標を設定する．接続情報の設定は
     * 交差点生成後でなければならない.
     *
     * Create intersections, set adjacent intersections, and set coordinates.
     * Adjacency must be set after all intersections are created.
     */
    SourceLines lines;
    if (_generateCSList() // [EV]
        && _generateIntersections(lines)
        && _setAdjacentIntersections(lines)
        && _setPositions(lines)
        && _setCSDeadend()) // [EV]
    {
        return true;
    }
    else
    {
        cerr << "Error: buildIntersections failed." << endl;
        return false;
    }
}

//======================================================================
bool IntersectionBuildDirector::_generateCSList()
{
    // EVモードでないときは読み込まない
    if (! AppMates::getGVManager().getFlag("FLAG_GEN_CS"))
    {
      return true;
    }

    string fname = AppMates::getGVManager().getString("CS_LIST_FILE");

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        cerr << "Error: cannot open file" << fname << "." << endl;
        exit(EXIT_FAILURE);
    }

    // 行番号と空欄を保持し、各欄の両端の空白だけを除去する。
    // Preserve line numbers and empty fields. Trim only outside each token.
    const char* whitespace = " \t\n\r\f\v";
    size_t lineNumber = 0;
    string line;
    while (getline(fin, line))
    {
        ++lineNumber;
        getSubstantialString(&line, '#');
        if (line.find_first_not_of(whitespace) == string::npos)
        {
            continue;
        }
        vector<string> tokens;
        getTokens(&tokens, line, ',');
        for (auto& token : tokens)
        {
            token.erase(0, token.find_first_not_of(whitespace));
            token.erase(token.find_last_not_of(whitespace) + 1);
        }
        const string& id = tokens.front();
        if (tokens.size() != 3 && tokens.size() != 4 && tokens.size() != 6
            && tokens.size() != 8 && tokens.size() != 9)
        {
            invalidCS(lineNumber, id, "expected id,capacity,kW[,policy[,metres,seconds[,basis,efficiency[,waiting_spaces]]]]");
        }
        if (!RoadMapBuilder::validIntersectionId(id))
        {
            invalidCS(lineNumber, id, "invalid station ID");
        }
        CSListVal record;
        record.lineNumber = lineNumber;
        if (tokens.size() >= 4)
        {
            if (tokens[3] == "ALLOW")
            {
                record.policy = PassagePolicy::Allow;
            }
            else if (tokens[3] == "FORBID")
            {
                record.policy = PassagePolicy::Forbid;
            }
            else if (tokens[3] != "AUTO")
            {
                invalidCS(lineNumber, id, "expected AUTO, ALLOW or FORBID");
            }
        }
        try
        {
            size_t end;
            record.capacity = stoi(tokens[1], &end);
            if (end != tokens[1].size() || record.capacity < 0)
            {
                invalidCS(lineNumber, id, "expected a nonnegative integer capacity");
            }
            record.ratingPower = nonnegativeValue(tokens[2]);
            if (tokens.size() >= 6)
            {
                record.passageMetres = nonnegativeValue(tokens[4]);
                record.passageSeconds = nonnegativeValue(tokens[5]);
            }
        }
        catch (const logic_error&)
        {
            invalidCS(lineNumber, id, "expected finite nonnegative capacity, kW, metres and seconds");
        }
        if (tokens.size() >= 8)
        {
            if (tokens[6] == "AC") record.powerBasis = CSNodeBase::PowerBasis::AC;
            else if (tokens[6] != "BATTERY")
            {
                invalidCS(lineNumber, id, "expected AC or BATTERY power basis");
            }
            try
            {
                record.efficiency = nonnegativeValue(tokens[7]);
            }
            catch (const logic_error&)
            {
                invalidCS(lineNumber, id, "expected a finite charging efficiency in (0, 1]");
            }
            if (!CSNodeBase::validEfficiency(record.efficiency))
            {
                invalidCS(lineNumber, id, "expected charging efficiency in (0, 1]");
            }
        }
        if (tokens.size() == 9)
        {
            try
            {
                size_t end;
                record.waitingSpaces = stoi(tokens[8], &end);
                if (end != tokens[8].size() || record.waitingSpaces < 0)
                    invalidCS(lineNumber, id, "expected a nonnegative integer waiting space count");
            }
            catch (const logic_error&)
            {
                invalidCS(lineNumber, id, "expected a nonnegative integer waiting space count");
            }
        }
        if (record.policy == PassagePolicy::Forbid
            && (record.passageMetres != 0 || record.passageSeconds != 0))
        {
            invalidCS(lineNumber, id, "forbidden passage requires zero metres and seconds");
        }
        const auto key = formatId(id, NUM_FIGURE_FOR_INTERSECTION);
        const auto inserted = _csList.emplace(key, record);
        if (!inserted.second)
        {
            const auto& first = inserted.first->second;
            string reason = "duplicate station ID " + key + ", first registered on line "
                            + to_string(first.lineNumber);
            if (record.policy != first.policy
                || record.passageMetres != first.passageMetres
                || record.passageSeconds != first.passageSeconds)
            {
                reason += ", conflicting passage policies";
            }
            if (record.powerBasis != first.powerBasis || record.efficiency != first.efficiency
                || record.capacity != first.capacity || record.waitingSpaces != first.waitingSpaces)
            {
                reason += ", conflicting charging settings";
            }
            invalidCS(lineNumber, id, reason);
        }
    }
    fin.close();
    return true;

}

//==============================================================================
bool IntersectionBuildDirector::_generateIntersections(SourceLines& lines)
{
    string fname = AppMates::getGVManager().getString("MAP_NETWORK_FILE");

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        cerr << "Error: cannot open file" << fname << "." << endl;
        exit(EXIT_FAILURE);
    }

    size_t lineNumber = 0;
    string line;
    vector<string> tokens;
    while (readMapRow(fin, lineNumber, line, tokens))
    {
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() < 2 || !RoadMapBuilder::validIntersectionId(tokens[0]))
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": invalid road network format - " << line << endl;
            return false;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling

        // 1番目のカラムは交差点の識別番号
        // First column is intersection ID number
        string id = tokens[0];

        // 2番目のカラムは交差点のタイプ
        // Second column is intersection type
        string type = tokens[1];

        // デバッグ用フラグが立っていたら交差点のタイプを上書き
        // Overwrite intersection type if debug flag is set
        if (AppMates::getGVManager().getFlag(
                "DEBUG_FLAG_ALL_SECTION_SINGLE_LANE_EACH_SIDE"))
        {
            type = type.replace(0, type.size(), type.size(), '1');
        }

        // Builderに交差点を生成させる
        // Let Builder generate intersection
        string               fmtId = formatId(id, NUM_FIGURE_FOR_INTERSECTION);
        const auto station = _csList.find(fmtId);
        const size_t degree = tokens.size() - 2;
        if (station != _csList.end())
        {
            // 普通CSは1方向、急速CSは2方向。交差点を生成する前に確認する。
            // Check the station shape before constructing the intersection.
            if ((degree != 1 && degree != 2) || type.size() != 2 * degree)
            {
                invalidCS(station->second.lineNumber, fmtId,
                          "unsupported station topology: degree=" + to_string(degree)
                          + ", type=" + type + ", expected 1 (normal) or 2 (fast) "
                            "neighbors with matching lane counts");
            }
        }
        else if (degree == 0)
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": invalid road network format - " << line << endl;
            return false;
        }
        const auto entry = lines.emplace(fmtId, InputLines {lineNumber, 0});
        if (!entry.second)
        {
            if (station != _csList.end())
            {
                invalidCS(station->second.lineNumber, fmtId,
                          "duplicate station ID in " + fname + " line "
                          + to_string(lineNumber) + " (first line "
                          + to_string(entry.first->second.network) + ")");
            }
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": duplicate Intersection[" << fmtId << "] (first line "
                 << entry.first->second.network << ")" << endl;
            return false;
        }
        IntersectionBuilder* builder;
        if (type.size() == 2)
        {
          if (station == _csList.end())
          {
            // typeが2桁の場合はODNodeが生成される
            // ODNode will be generated if type is 2 digits
            builder = new ODNodeBuilder(_roadMapBuilder);
          }
          else
          {
            // [EV]
            builder = new CSNodeNormalBuilder(_roadMapBuilder);
          }
        }
        else
        {
          if (station == _csList.end())
          {
            // 通常の交差点
            // Standard intersection
            builder = new IntersectionBuilder(_roadMapBuilder);
          }
          else
          {
            // [EV]
            builder = new CSNodeFastBuilder(_roadMapBuilder);
          }
        }
        Intersection* inter = builder->build(fmtId, type, _roadMap);
        assert(inter);

        // 普通CSは終点専用のため、既定以外の通過設定を受け付けない。
        // A normal station is a destination and accepts only the defaults.
        CSNodeBase* cs = dynamic_cast<CSNodeBase*>(inter);
        if (cs && station != _csList.end())
        {
            const auto& record = station->second;
            if (dynamic_cast<CSNodeNormal*>(cs)
                && (record.policy != PassagePolicy::Auto
                    || record.passageMetres != 0 || record.passageSeconds != 0))
            {
                invalidCS(record.lineNumber, fmtId, "normal stations require AUTO and zero passage costs");
            }
            cs->setCapacity(record.capacity);
            if (record.waitingSpaces >= 0) cs->setWaitingSpaces(record.waitingSpaces);
            cs->setRatingPower(record.ratingPower);
            cs->setChargingConversion(record.powerBasis, record.efficiency);
            cs->setPassagePolicy(record.policy, record.passageMetres,
                                 record.passageSeconds, record.lineNumber);
            if (record.capacity == 0 || record.ratingPower == 0)
            {
                cerr << "WARNING: " << AppMates::getGVManager().getString("CS_LIST_FILE")
                     << " line " << record.lineNumber << " CS[" << fmtId
                     << "]: charging unavailable (capacity=" << record.capacity
                     << ", rated power=" << record.ratingPower << " kW)" << endl;
            }
        }

        _roadMap->addIntersection(inter);
        _roadMapBuilder->addIntersectionBuilder(fmtId, builder);
    }
    fin.close();

    for (const auto& station : _csList)
    {
        if (!_roadMap->intersection(station.first))
        {
            invalidCS(station.second.lineNumber, station.first, "unknown station ID in " + fname);
        }
    }

    // 指定時だけ施設合計の上限を読み込む。0 と未指定を区別する。
    // A missing setting is unlimited. An explicit zero pauses the whole site.
    const auto& gv = AppMates::getGVManager();
    const auto& path = gv.getString("CS_SITE_POWER_FILE");
    if (gv.getFlag("FLAG_GEN_CS") && !path.empty())
    {
        ifstream input(path);
        if (!input)
        {
            cerr << "ERROR: cannot open CS_SITE_POWER_FILE " << path << endl;
            return false;
        }
        map<string, size_t> seen;
        string row;
        size_t number = 0;
        while (getline(input, row))
        {
            ++number;
            getSubstantialString(&row, '#');
            if (row.find_first_not_of(" \t\r") == string::npos) continue;
            vector<string> values;
            getTokens(&values, row, ',');
            for (auto& value : values)
            {
                value.erase(0, value.find_first_not_of(" \t\r"));
                value.erase(value.find_last_not_of(" \t\r") + 1);
            }
            double kw;
            if (values.size() == 2 && count(row.begin(), row.end(), ',') == 1
                && RoadMapBuilder::validIntersectionId(values[0])
                && coordinate(values[1], kw))
            {
                const auto key = formatId(values[0], NUM_FIGURE_FOR_INTERSECTION);
                auto* cs = dynamic_cast<CSNodeBase*>(_roadMap->intersection(key));
                if (cs && seen.emplace(key, number).second && cs->setSitePowerKW(kw)) continue;
            }
            cerr << "ERROR: " << path << " line " << number
                 << ": expected a unique known CS ID and nonnegative site kW" << endl;
            return false;
        }
    }

    // サブコンテナにコピー
    // Copy to subcontainer
    for (auto itr : _roadMapBuilder->intersectionBuilders())
    {
        _builders.emplace_back(itr.second);
    }

    return true;
}

//==============================================================================
bool IntersectionBuildDirector::_setAdjacentIntersections(const SourceLines& lines)
{
    string fname = AppMates::getGVManager().getString("MAP_NETWORK_FILE");

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        cerr << "Error: cannot open file" << fname << "." << endl;
        exit(EXIT_FAILURE);
    }

    size_t lineNumber = 0;
    string line;
    vector<string> tokens;
    while (readMapRow(fin, lineNumber, line, tokens))
    {
        if (tokens.size() < 2 || !RoadMapBuilder::validIntersectionId(tokens[0]))
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": invalid road network format - " << line << endl;
            return false;
        }

        string id        = tokens[0];
        string type      = tokens[1];
        string thisFmtId = formatId(id, NUM_FIGURE_FOR_INTERSECTION);

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        /*
         * 不正な行の処理
         *   次数がnの交差点のタイプは2n桁でなければならない
         *
         * Invalid line handling
         *   Type of intersection of degree n must be 2n digits
         */
        if (tokens.size() != type.size() / 2 + 2)
        {
            cerr << "ERROR: Intersection[" << thisFmtId << "] must have "
                 << type.size() / 2 << " adjacent Intersections, but there are "
                 << tokens.size() - 2 << " Intersections given." << endl
                 << " - " << line << endl;
            exit(EXIT_FAILURE);
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        IntersectionBuilder* builder
            = _roadMapBuilder->intersectionBuilder(thisFmtId);
        Intersection* inter = builder ? builder->intersection() : nullptr;
        if (!inter)
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": Intersection[" << thisFmtId << "] not found." << endl;
            return false;
        }

        // 隣接交差点のポインタを設定する
        // Set pointers for adjacent intersections
        const auto station = _csList.find(thisFmtId);
        for (unsigned int i = 2; i < tokens.size(); i++)
        {
            if (!RoadMapBuilder::validIntersectionId(tokens[i]))
            {
                cerr << "ERROR: " << fname << " line " << lineNumber
                     << ": invalid neighbor [" << tokens[i]
                     << "] of Intersection[" << thisFmtId << "]" << endl;
                return false;
            }
            string thatFmtId = formatId(tokens[i], NUM_FIGURE_FOR_INTERSECTION);
            IntersectionBuilder* nextBuilder
                = _roadMapBuilder->intersectionBuilder(thatFmtId);
            Intersection* nextInter = nextBuilder ? nextBuilder->intersection() : nullptr;
            if (!nextInter || nextInter == inter || inter->direction(nextInter) >= 0)
            {
                if (station != _csList.end())
                {
                    invalidCS(station->second.lineNumber, thisFmtId,
                              "invalid neighbor " + thatFmtId + ", degree=" + to_string(tokens.size() - 2)
                              + ", expected distinct adjacent intersections");
                }
                const char* reason = "is duplicated";
                if (!nextInter)
                {
                    reason = "not found";
                }
                else if (nextInter == inter)
                {
                    reason = "is a self reference";
                }
                cerr << "ERROR: " << fname << " line " << lineNumber
                     << ": next Intersection[" << thatFmtId
                     << "] of Intersection[" << thisFmtId << "] " << reason
                     << endl;
                return false;
            }
            /*
             * Builder同士の隣接関係と同時に交差点同士の隣接関係を設定する
             *
             * Set the adjacency relationship between intersections at the same
             * time as the adjacency relationship between builders
             */
            builder->setNextIntersectionBuilder(nextBuilder);
        }
    }

    // 一方通行でも単路の両端で方向番号が必要。
    // Even one-way sections need a direction index at both ends.
    for (const auto& entry : _roadMap->intersections())
    {
        const auto* inter = entry.second;
        for (int i = 0; i < inter->numNexts(); ++i)
        {
            const auto* neighbor = inter->next(i);
            if (neighbor->direction(inter) >= 0)
            {
                continue;
            }
            const auto station = _csList.find(entry.first);
            if (station != _csList.end())
            {
                invalidCS(station->second.lineNumber, entry.first,
                          "missing reverse adjacency at " + neighbor->id()
                          + ", degree=" + to_string(inter->numNexts()));
            }
            cerr << "ERROR: " << fname << " line " << lines.at(entry.first).network
                 << ": Intersection[" << entry.first << "] missing reverse adjacency at "
                 << "Intersection[" << neighbor->id() << "] (line "
                 << lines.at(neighbor->id()).network << ")" << endl;
            return false;
        }
    }
    return true;
}

//==============================================================================
bool IntersectionBuildDirector::_setPositions(SourceLines& lines)
{
    string fname = AppMates::getGVManager().getString("MAP_POSITION_FILE");

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        cerr << "Error: cannot open file" << fname << "." << endl;
        exit(EXIT_FAILURE);
    }

    size_t lineNumber = 0;
    string line;
    vector<string> tokens;
    while (readMapRow(fin, lineNumber, line, tokens))
    {
        if ((tokens.size() != 3 && tokens.size() != 4)
            || !RoadMapBuilder::validIntersectionId(tokens[0]))
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": invalid map position format - " << line << endl;
            return false;
        }
        const string id = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);
        const auto found = lines.find(id);
        if (found == lines.end())
        {
            cerr << "WARNING: " << fname << " line " << lineNumber
                 << ": Intersection[" << id << "] not found." << endl;
            continue;
        }
        auto& first = found->second.position;
        if (first)
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": duplicate position for Intersection[" << id
                 << "] (first line " << first << ")" << endl;
            return false;
        }
        double x, y, z = 0;
        if (!coordinate(tokens[1], x) || !coordinate(tokens[2], y)
            || (tokens.size() == 4 && !coordinate(tokens[3], z)))
        {
            cerr << "ERROR: " << fname << " line " << lineNumber
                 << ": invalid position for Intersection[" << id
                 << "] - " << line << endl;
            return false;
        }
        _roadMap->intersection(id)->setCenter(AmuPoint(x, y, z));
        first = lineNumber;
    }

    // 原点も有効な座標なので、座標値ではなく入力行の有無を調べる。
    // The origin is valid. Check coverage by row, not by coordinate value.
    bool complete = true;
    for (const auto& entry : lines)
    {
        if (!entry.second.position)
        {
            cerr << "ERROR: " << fname << ": missing position for Intersection["
                 << entry.first << "] declared in "
                 << AppMates::getGVManager().getString("MAP_NETWORK_FILE")
                 << " line " << entry.second.network << endl;
            complete = false;
        }
    }
    return complete;
}

//==============================================================================
bool IntersectionBuildDirector::setIncidentSections()
{
    for (auto itr : _roadMap->sections())
    {
        Section*        section  = itr.second;
        SectionBuilder* sBuilder = _roadMapBuilder->sectionBuilder(section);
        for (int i = 0; i < 2; i++)
        {
            /*
             * 隣接交差点の方向を定め，その間の単路部も同じ方向に関連付けて登録
             *
             * Determine the direction of adjacent intersection, and register
             * the section between two intersections in association with the
             * same direction.
             */
            Intersection*        inter = section->intersection(i);
            IntersectionBuilder* iBuilder
                = _roadMapBuilder->intersectionBuilder(inter);

            int dir = inter->direction(section->anotherIntersection(inter));
            /*
             * Builder同士の隣接関係と同時に交差点同士の隣接関係を設定する
             *
             * Set the adjacency relationship between intersections at the same
             * time as the adjacency relationship between builders
             */
            iBuilder->setNextSectionBuilder(dir, sBuilder);

            // あわせて単路部と_linkFlowRecodsの関連付けもおこなう
            // Also, associate the section to the link travel record.
            LinkFlowRecord* record = inter->linkFlowRecord(dir);
            record->setSection(section);
            record->setDirection(dir);
            section->setLinkFlowRecord(i, record);
        }
    }
    return true;
}

//==============================================================================
bool IntersectionBuildDirector::setInternalInfo()
{
    // フラグが立っていたらファイルによる設定を無視する
    // Ignore file setting if flag is set
    bool ignoresFile = false;
    if (AppMates::getGVManager().getFlag(
            "DEBUG_FLAG_ALL_SECTION_SINGLE_LANE_EACH_SIDE"))
    {
        ignoresFile = true;
    }

    return (
        (ignoresFile || _setWalkWidth())
        && _setInternalStructure(!ignoresFile));
}

//==============================================================================
bool IntersectionBuildDirector::_setWalkWidth()
{
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("INTERSECTION_STRUCT_FILE");
    ostringstream ss;
    ss << "read intersection struct file (" << gv.stripDataDir(fname)
       << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return true;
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
        if (tokens.size() != 3)
        {
            cerr << "WARNING: intersection struct"
                 << " - invalid number of token" << endl;
            cerr << "  " << line << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling

        // 1番目のカラムは交差点の識別番号
        // First column is intersection ID number
        if (!RoadMapBuilder::validIntersectionId(tokens[0]))
        {
            cerr << "WARNING: intersection struct - invalid intersection ID: "
                 << line << endl;
            continue;
        }
        string id = formatId(tokens[0], NUM_FIGURE_FOR_INTERSECTION);
        IntersectionBuilder* builder = dynamic_cast<IntersectionBuilder*>(
            _roadMapBuilder->intersectionBuilder(id));
        if (!builder)
        {
            cerr << "WARNING: intersection struct" << " - IntersectionBuilder["
                 << id << "] does not exist." << endl;
            continue;
        }

        // 2番目のカラムは歩道幅
        // Second column is sidewalk width
        builder->setSidewalkWidth(atof(tokens[1].c_str()));

        // 3番目のカラムは横断歩道幅
        // Third column is crosswalk width
        builder->setCrosswalkWidth(atof(tokens[2].c_str()));
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

//==============================================================================
bool IntersectionBuildDirector::_setInternalStructure(bool readsFile)
{
    /*
     * 交差点設定ファイルを読み，相対方向テーブル，多角形の頂点を作る．あわせて
     * レーン接続情報を読み，保存しておく(生成は後で行う)．全交差点の車道頂点が
     * ないと横断歩道を作れないので先に作る
     *
     * Read intersection configuration file and create relative direction table
     * and polygon vertexes. At the same time, read and save lane connection
     * configuration (creation will be done later). Because crosswalks cannot be
     * created without polygon vertexes at all intersections, define them first.
     */
    string ssPre("read intersection configuration file ... ");
    amu::msg::status(cout, ssPre);
    for (auto itr : _roadMapBuilder->intersectionBuilders())
    {
        IntersectionBuilder* internalBuilder
            = dynamic_cast<IntersectionBuilder*>(itr.second);
        if (!internalBuilder)
        {
            // ODNodeは処理の対象としない
            // ODNode is not processed
            if (dynamic_cast<ODNodeBuilder*>(itr.second))
            {
                amu::msg::warn(
                    "ODNode[" + itr.first
                    + "] is not needed to set internal structure");
                continue;
            }
            else
            {
                amu::msg::error(
                    "Builder[" + itr.first + "] is not an IntersectionBuilder");
                exit(EXIT_FAILURE);
            }
        }
        Intersection* inter = internalBuilder->intersection();
        assert(inter);

        bool     buildsFromFile = false;
        ifstream fin;
        if (readsFile)
        {
            string path = AppMates::getGVManager().getString(
                "INTERSECTION_ATTRIBUTE_DIRECTORY");
            string fname = path + inter->id() + ".txt";
            fin.open(fname.c_str(), ios::in);

            if (fin)
            {
                if (typeid(*inter) == typeid(ODNode)
                    || typeid(*inter) == typeid(CSNodeFast) // [EV]
                    || typeid(*inter) == typeid(CSNodeNormal)) // [EV]
                {
                    // ODNode ならファイルを無視する
                    // Ignore configuration file
                    ostringstream ss;
                    ss << "ignore ODNode[" << inter->id()
                       << "] configuration file";
                    amu::msg::warn(ss.str());
                }
                else
                {
                    ostringstream ss;
                    ss << ssPre << "Intersection[" << inter->id() << "]";
                    amu::msg::status(cout, ss.str());
                    buildsFromFile = true;
                }
            }
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 内部構造を決定する
        // Define internal structure
        bool result;
        if (buildsFromFile)
        {
            result = internalBuilder->setInternalInfo(&fin);
            fin.close();
        }
        else
        {
            result = internalBuilder->setInternalInfo(nullptr);
        }
        if (!result)
        {
            return false;
        }
    }

    amu::msg::status(cout, (ssPre + "done"));
    return true;
}

//==============================================================================
bool IntersectionBuildDirector::_setCSDeadend()
{
    // EVモードでないときは実行しない
    if (! AppMates::getGVManager().getFlag("FLAG_GEN_CS"))
    {
      return true;
    }

    for (CSNodeBase* cs : _roadMap->csNodes())
    {
        const auto line = _csList.at(cs->id()).lineNumber;
        const bool normal = dynamic_cast<CSNodeNormal*>(cs) != nullptr;
        if (cs->numNexts() != (normal ? 1 : 2))
        {
            invalidCS(line, cs->id(), "invalid station degree=" + to_string(cs->numNexts()));
        }
        bool deadend = false;
        for (int i = 0; i < cs->numNexts(); ++i)
        {
            const auto* neighbor = cs->next(i);
            deadend = deadend || neighbor->numNexts() == 1;
        }
        if (normal)
        {
            continue;
        }
        cs->setDeadend(deadend);
        if (!cs->allowsPassage() && (cs->passageMetres() != 0 || cs->passageSeconds() != 0))
        {
            invalidCS(line, cs->id(),
                      "AUTO forbids passage at a dead end and requires zero metres and seconds");
        }
    }
    return true;
}

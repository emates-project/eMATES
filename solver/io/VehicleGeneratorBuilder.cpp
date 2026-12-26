/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleGeneratorBuilder.cpp
 */
#include "VehicleGeneratorBuilder.hpp"
#include "../AppMates.hpp"
#include "../CSNodeFast.hpp"
#include "../Config.hpp"
#include "../CustomMessage.hpp"
#include "../GVManager.hpp"
#include "../ODNodeGroup.hpp"
#include "../VehicleEVTypeProperty.hpp"
#include "../VehicleTypeManager.hpp"
#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>
#include <algorithm>
#include <cassert>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using namespace amu::converter;
using namespace amu::string_operator;

namespace
{
    // 空行とコメント行を含む物理行番号を保持する。
    // Keep physical line numbers, including blanks and comments.
    bool readGenerationRow(istream& fin, size_t& lineNumber, string& line,
                           vector<string>& tokens)
    {
        while (getline(fin, line))
        {
            ++lineNumber;
            getAdjustString(&line);
            if (line.empty()) continue;
            tokens.clear();
            getTokens(&tokens, line, ',');
            return true;
        }
        return false;
    }

    // formatId は長過ぎる ID を切り詰めるので、変換前に確認する。
    // Reject malformed IDs before formatId can truncate them.
    bool validId(const string& value, size_t width)
    {
        return !value.empty() && value.size() <= width
               && value.find_first_not_of("0123456789") == string::npos;
    }

    bool readCount(const string& token, int& count)
    {
        istringstream input(token);
        return (input >> count) && input.eof() && count >= 0;
    }
}

void VehicleGeneratorBuilder::_reportInputError(
    const string& file, size_t line, const string& field, const string& value,
    const string& message)
{
    cerr << "ERROR: " << file << ":" << line << ": " << field << "="
         << value << ": " << message << endl;
    _hasInputErrors = true;
}

//======================================================================
VehicleGenerator* VehicleGeneratorBuilder::buildVehicleGenerator()
{
    _hasInputErrors = false;
    _reportedAccess.clear();
    _generator = new VehicleGenerator(_roadMap);

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 標準的な発生交通量(単路ごと, 台/h) を設定する
    // Set standard generation volume (per section, /h)
    const char* names[] = {"DEFAULT_TRAFFIC_VOLUME_WIDE",
                           "DEFAULT_TRAFFIC_VOLUME_NORMAL",
                           "DEFAULT_TRAFFIC_VOLUME_NARROW"};
    for (unsigned int level = 0; level < 3; ++level)
    {
        double value = AppMates::getGVManager().getNumeric(names[level]);
        if (!isfinite(value) || value < 0 || value > INT_MAX)
        {
            cerr << "ERROR: " << names[level] << "=" << value
                 << ": expected finite nonnegative traffic volume in int range"
                 << endl;
            _hasInputErrors = true;
            value = 0;
        }
        _generator->setDefaultTrafficVolume(level, static_cast<int>(value));
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * ODノードの設定
     *   _readODGroupFile()の呼び出しは標準的な発生交通量を設定した後で
     *   なければならない．
     *
     * ODNode settings
     *   Calling _readODGroupFile() must be after setting the standard
     *   generation volume.
     */
    _readExcludedODNodes();
    _classifyODNodes();
    _readODGroupFile();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /*
     * 車両発生テーブルの読み込み
     *   ODノードグループの定義後でなければならない
     *
     * Load vehicle generation tables
     *   This must be after definition of ODNode groups.
     */
    if (AppMates::getGVManager().getFlag("FLAG_INPUT_VEHICLE"))
    {
        _setUpGeneratingTables();
    }

    // 明示的な発生表が正しい場合に限り、不足する需要を補う。
    // Only fill gaps in demand after validating the explicit tables.
    if (!_hasInputErrors
        && AppMates::getGVManager().getFlag("FLAG_GEN_RAND_VEHICLE"))
    {
        _setUpRandomGeneratingTable();
    }
    if (_hasInputErrors)
    {
        delete _generator;
        _generator = nullptr;
        return nullptr;
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 経路探索パラメータの設定
    // Set routing parameters
    _readVehicleRoutingParams();
    _readVehicleRoutingPrefRank();

    return _generator;
}


//======================================================================
void VehicleGeneratorBuilder::_readExcludedODNodes()
{
    assert(_generator);
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("OD_NODE_EXCLUSION_FILE");
    ostringstream ss;
    ss << "read ODNode exclusion file (" << gv.stripDataDir(fname)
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

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() != 2)
        {
            cerr << "WARNING: invalid ODNode exclusion format - "
                 << line << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling

        // 第1カラムは"O", "D", "OD"のいずれか，第2カラムはノードID
        // 1st column is either "O", "D" or "OD", 2nd column is node ID
        if (tokens[0] == "O" || tokens[0] == "OD")
        {
            _excludedStarts.push_back(
                formatId(tokens[1], NUM_FIGURE_FOR_INTERSECTION));
        }
        if (tokens[0] == "D" || tokens[0] == "OD")
        {
            _excludedGoals.push_back(
                formatId(tokens[1], NUM_FIGURE_FOR_INTERSECTION));
        }
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

//======================================================================
void VehicleGeneratorBuilder::_classifyODNodes()
{
    assert(_generator);

    /*
     * 除外ファイルで指定されていないODノードをレベル分けして格納する
     *
     * Store ODNodes not specified in the exclusion file by dividing
     * them into levels
    */
    for (auto itr : _roadMap->odNodes())
    {
        int startLevel = _generator->getStartLevel(itr);
        if (startLevel >= 0 && startLevel < 3)
        {
            if (find(
                    _excludedStarts.begin(), _excludedStarts.end(),
                    itr->id())
                == _excludedStarts.end())
            {
                _generator->addStartLevel(startLevel, itr);
                _generator->addStartNode(itr);
            }
            else
            {
                _generator->addExcludedRandomStartNode(itr);
            }
        }

        int goalLevel = _generator->getGoalLevel(itr);
        if (goalLevel >= 0 && goalLevel < 3)
        {
            if (find(
                    _excludedGoals.begin(), _excludedGoals.end(),
                    itr->id())
                == _excludedGoals.end())
            {
                _generator->addGoalLevel(goalLevel, itr);
                _generator->addGoalNode(itr);
            }
            else
            {
                _generator->addExcludedRandomGoalNode(itr);
            }
        }
    }
}

//======================================================================
void VehicleGeneratorBuilder::_readODGroupFile()
{
    assert(_generator);
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("OD_GROUP_FILE");
    ostringstream ss;
    ss << "read ODNode group file (" << gv.stripDataDir(fname)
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

    size_t lineNumber = 0, header = 0;
    string line;
    vector<string> tokens;
    ODNodeGroup* group = nullptr;
    GroupingType mode = GroupingType::NONE;
    int remaining = 0;

    // 次のヘッダー又は EOF に達した時点で前のグループを検査する。
    // Finalize the previous group on a new header and also at EOF.
    auto finishGroup = [&]() {
        if (!group) return;
        if (remaining)
        {
            _reportInputError(fname, header, "group", group->id(),
                              "missing " + to_string(remaining) + " member(s)");
        }
        if (!group->hasUsableWeight())
        {
            _reportInputError(fname, header, "group", group->id(),
                              "no usable selection weight (expected 1..INT_MAX)");
        }
        group = nullptr;
    };

    while (readGenerationRow(fin, lineNumber, line, tokens))
    {
        if (tokens.size() == 3)
        {
            finishGroup();
            header = lineNumber;
            if (tokens[0] == "O") mode = GroupingType::START;
            else if (tokens[0] == "D") mode = GroupingType::GOAL;
            else if (tokens[0] == "OD") mode = GroupingType::PAIR;
            else
            {
                _reportInputError(fname, header, "kind", tokens[0],
                                  "expected O, D or OD");
                continue;
            }
            if (!validId(tokens[1], NUM_FIGURE_FOR_OD_GROUP))
            {
                _reportInputError(fname, header, "group", tokens[1],
                                  "invalid group ID");
                continue;
            }
            string id = formatId(tokens[1], NUM_FIGURE_FOR_OD_GROUP);
            if (_generator->odGroup(mode, id))
            {
                _reportInputError(fname, header, "group", tokens[1],
                                  "duplicate group of kind " + tokens[0]);
                continue;
            }
            if (!readCount(tokens[2], remaining) || !remaining)
            {
                _reportInputError(fname, header, "memberCount", tokens[2],
                                  "expected a positive member count");
                continue;
            }
            group = new ODNodeGroup(id);
            _generator->addODGroup(mode, group);
            continue;
        }

        const bool pair = mode == GroupingType::PAIR;
        if (!group || remaining == 0 || tokens.size() != (pair ? 2u : 1u))
        {
            _reportInputError(fname, lineNumber, "member", line,
                              "unexpected OD group member");
            continue;
        }
        --remaining;
        ODNode* first = _checkedEndpoint(
            fname, lineNumber, tokens[0], mode != GroupingType::GOAL);
        if (pair)
        {
            ODNode* goal = _checkedEndpoint(fname, lineNumber, tokens[1], false);
            if (!first || !goal) continue;
            // 整数積のオーバーフローを避ける。
            // Multiply in double precision to avoid integer overflow.
            double startWeight = _generator->defaultTrafficVolume(
                _generator->getStartLevel(first));
            double goalWeight = _generator->defaultTrafficVolume(
                _generator->getGoalLevel(goal));
            group->addODPair(first, goal, sqrt(startWeight * goalWeight));
        }
        else if (first)
        {
            int level = mode == GroupingType::START
                      ? _generator->getStartLevel(first)
                      : _generator->getGoalLevel(first);
            group->addODSolo(first, _generator->defaultTrafficVolume(level));
        }
    }
    finishGroup();
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

//======================================================================
void VehicleGeneratorBuilder::_setUpGeneratingTables()
{
    assert(_generator);

    {
        // generateTable
        string fname
            = AppMates::getGVManager().getString("GENERATE_TABLE");
        if (!fname.empty())
        {
            _readGeneratingTableFile(
                GeneratingTableType::NORMAL, fname);
        }
    }
    {
        // defaultGenerateTable
        string fname = AppMates::getGVManager().getString(
            "DEFAULT_GENERATE_TABLE");
        if (!fname.empty())
        {
            _readGeneratingTableFile(
                GeneratingTableType::DEFAULT, fname);
        }
    }
    {
        // fixedGenerateTable
        string fname = AppMates::getGVManager().getString(
            "FIXED_GENERATE_TABLE");
        if (!fname.empty())
        {
            _readGeneratingTableFile(GeneratingTableType::FIXED, fname);
        }
    }
    {
        // groupedGenerateTable
        string fname = AppMates::getGVManager().getString(
            "GROUPED_GENERATE_TABLE");
        if (!fname.empty())
        {
            _readGeneratingTableFile(GeneratingTableType::GROUP, fname);
        }
    }
}

//======================================================================
void VehicleGeneratorBuilder::_setUpRandomGeneratingTable()
{
    for (auto itr : _generator->startNodes())
    {
        vector<string> dummyGates;
        dummyGates.clear();
        dummyGates.emplace_back(itr->id());
        dummyGates.emplace_back("******");

        int startLevel = _generator->getStartLevel(itr);
        if (startLevel < 0)
        {
            // ノードからの流出車線がない -> originにならない
            // No outflow lane from node -> not be an origin
            continue;
        }

        /*
         * 発生交通量がgenerateTable, defaultGenerateTableによって
         * 指定されている交差点はランダム発生の対象から除外する．
         * fixedTable, groupedTableによる指定は除外の根拠としない．
         *
         * Intersections whose generation volume is given by
         * generateTable or defaultGenerateTable are excluded from
         * random generation. On the other hand, specification by
         * fixedTable and groupedTable are not grounds for exclusion.
         */
        vector<const GeneratingTableCell*> validGTCells;
        _generator->table().getValidGTCells(itr->id(), validGTCells);
        _generator->defaultTable().getValidGTCells(
            itr->id(), validGTCells);

        double volume
            = _generator->defaultTrafficVolume(startLevel)
              * AppMates::getGVManager().getNumeric("RANDOM_OD_FACTOR");

        if (validGTCells.empty())
        {
            if (volume > 0 && !_generator->randomGoalWeight(itr))
            {
                cerr << "ERROR: random demand origin=" << itr->id()
                     << ": no usable destination weight" << endl;
                _hasInputErrors = true;
                continue;
            }
            /*
             * 有効なGeneratingTableCellが見つからなかった場合，常に
             * デフォルト交通量を適用．うち90%を普通車(PASSENGER)，
             * 10%を大型車(TRUCK)とする．
             * 
             * In the case no valid GeneratingTableCells were found,
             * always apply default generation volume. Of these,
             * 90% are PASSENGER, 10% are TRUCK.
             */
            GeneratingTableCell* cell1
                = new GeneratingTableCell(_numCells);
            _numCells++;
            if (cell1->setValues(
                    0, 86400000, volume * 0.9,
                    VehicleType(VehicleCategory::PASSENGER, 0),
                    dummyGates))
            {
                _generator->addGTCellToTable(
                    GeneratingTableType::RANDOM, cell1);
            }
            else
            {
                delete cell1;
            }
            GeneratingTableCell* cell2
                = new GeneratingTableCell(_numCells);
            _numCells++;
            if (cell2->setValues(
                    0, 86400000, volume * 0.1,
                    VehicleType(VehicleCategory::TRUCK, 0), dummyGates))
            {
                _generator->addGTCellToTable(
                    GeneratingTableType::RANDOM, cell2);
            }
            else
            {
                delete cell2;
            }
        }
    }

    // テーブルをソートする
    // sort table
    _generator->sortGeneratingTable(GeneratingTableType::RANDOM);
}

//======================================================================
void VehicleGeneratorBuilder::_readVehicleRoutingParams()
{
    /*
     * RoutingParamIndex の順に7列または8列の重みを単位変換せずに読み込む。
     * 距離 [m]、走行時間 [s]、直進・左折・右折 [各回数]、
     * 給電 [s]、CS価格 [設定元の単位]、任意の待ち時間 [s] に対する係数。
     *
     * Read seven or eight weights in RoutingParamIndex order without conversion.
     * They apply to distance [m], travel time [s], straight/left/right
     * counts, service [s], price [as supplied] and optional wait [s].
     */
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("VEHICLE_ROUTE_PARAM_FILE");
    ostringstream ss;
    ss << "read vehicle routing parameter file ("
       << gv.stripDataDir(fname) << ") ... ";

    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
    }
    else
    {
        amu::msg::status(cout, ss.str());
    }

    size_t lineNumber = 0;
    string line;
    while (getline(fin, line))
    {
        ++lineNumber;
        getAdjustString(&line);
        if (line.empty()) continue;
        vector<string> tokens;
        getTokens(&tokens, line, ',');

        // GUI と同じ重み検査を使い、物理行と実列数を報告する。
        // Share validation with the GUI, reporting the physical line and width.
        auto param = VehicleGenerator::parseRoutingParam(tokens);
        if (param.empty())
        {
            cerr << "WARNING: " << fname << ":" << lineNumber
                 << ": invalid routing parameter file format, got " << tokens.size()
                 << " columns, expected 7 or 8 finite weights (wait >= 0): " << line << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        _generator->addRoutingParam(param);
    }
    if (fin.is_open())
    {
        if (_generator->routingParams().empty())
        {
            cerr << "WARNING: " << fname
                 << ": no valid routing profiles, using the two default profiles" << endl;
        }
        fin.close();
        ss << "done";
        amu::msg::status(cout, ss.str());
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 有効なパラメータが1つもない場合はデフォルト値を用いる
    // 既定の2組とも7列入力と同じく待ちの重みは1、給電と価格は0。
    // Both seven-column defaults weight waiting at 1 and service and price at 0.
    // Use default values ​​if no valid parameters are available
    if (_generator->routingParams().size() == 0)
    {
        {
            vector<double> param(VEHICLE_ROUTING_PARAMETER_SIZE, 0);
            param[toUnderlying(RoutingParamIndex::DISTANCE)] = 1.0;
            _generator->addRoutingParam(param);
        }
        {
            vector<double> param(VEHICLE_ROUTING_PARAMETER_SIZE, 0);
            param[toUnderlying(RoutingParamIndex::TIME)] = 1.0;
            _generator->addRoutingParam(param);
        }
    }

    return;
}

//======================================================================
void VehicleGeneratorBuilder::_readVehicleRoutingPrefRank()
{
    GVManager&    gv    = AppMates::getGVManager();
    string        fname = gv.getString("VEHICLE_ROUTE_PREFRANK_FILE");
    ostringstream ss;
    ss << "read vehicle routing preferred network rank file ("
       << gv.stripDataDir(fname) << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());

        unsigned int rank
            = AppMates::getRouterManager().highestNetworkRank();
        double remain = 1.0;
        double prob;
        double except = 0.05;
        for (; rank >= 2; rank--)
        {
            // rank>=2
            except = remain * except;
            prob   = remain - except;
            _generator->addRoutingPrefRank(rank, prob);
            remain -= prob;
        }
        // rank==1
        _generator->addRoutingPrefRank(1, remain);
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

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 不正な行の処理
        // Invalid line handling
        if (tokens.size() != 2)
        {
            cerr << "WARNING: invalid vehicle routing preferred network"
                 << " rank file format - " << line << endl;
            continue;
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 正常な行の処理
        // Valid line handling
        const int rank = parsePreferredNetworkRank(tokens[0]);
        if (!rank)
        {
            cerr << "ERROR: invalid preferred network rank in " << fname
                 << " (expected a positive integer) - " << line << endl;
            exit(EXIT_FAILURE);
        }
        double prob = stof(tokens[1]);
        _generator->addRoutingPrefRank(rank, prob);
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

//======================================================================
void VehicleGeneratorBuilder::_readGeneratingTableFile(
    GeneratingTableType type, const string& fname)
{
    GVManager&    gv = AppMates::getGVManager();
    ostringstream ss;
    ss << "read GeneratingTable type [type=" << toUnderlying(type)
       << "] (" << gv.stripDataDir(fname) << ") ... ";

    // ファイルを読み込む
    // Load file
    ifstream fin(fname.c_str(), ios::in);
    if (!fin.good())
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return;
    }
    amu::msg::status(cout, ss.str());

    size_t         lineNumber = 0;
    string         line;
    vector<string> tokens;
    while (readGenerationRow(fin, lineNumber, line, tokens))
    {
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        vector<string> gates;
        GeneratingTableCell* cell = new GeneratingTableCell(_numCells++);
        if (!_readGates(fname, lineNumber, type, tokens, cell, gates))
        {
            delete cell;
            continue;
        }
        bool           setValueResult = false;

        if (type == GeneratingTableType::NORMAL
            || type == GeneratingTableType::DEFAULT)
        {
            /*
             * [0]  適用開始時刻    time to start applying
             * [1]  適用終了時刻    time to end applying
             * [2]  出発地ID        origin node ID   
             * [3]  目的地ID        destination node ID
             * [4]  交通量          generation volume
             * [5]  車種ID          vehicle type ID
             * [6]  経由地の数      number of gates
             * [7+] 経由地IDの列挙  list of gate IDs
             */
            setValueResult = cell->setValues(
                stoul(tokens[0]), stoul(tokens[1]),
                _str2volume(tokens[4]), VehicleType(tokens[5]), gates);
        }
        else if (type == GeneratingTableType::FIXED)
        {
            /*
             * [0]  適用開始時刻    time to start applying
             *   適用終了時刻は開始時刻と同一
             *   Time to end applying is the same as the start
             * [1]  出発地ID        origin node ID   
             * [2]  目的地ID        destination node ID
             *   交通量は指定しない
             *   Generation volume is not given
             * [3]  車種ID          vehicle type ID
             * [4]  経由地の数      number of gates
             * [5+] 経由地IDの列挙  list of gate IDs
             */
            setValueResult = cell->setValues(
                stoul(tokens[0]), stoul(tokens[0]), 1,
                VehicleType(tokens[3]), gates);
        }
        else if (type == GeneratingTableType::GROUP)
        {
            /*
             * [0]  適用開始時刻            time to start applying
             * [1]  適用終了時刻            time to end applying
             * [2]  出発地グループ化フラグ  origin grouping flag
             * [3]  出発地ID                origin node ID
             * [4]  目的地グループ化フラグ  destination grouping flag   
             * [5]  目的地ID                destination node ID
             * [6]  交通量                  generation volume
             * [7]  車種ID                  vehicle type ID
             * [8]  経由地の数              number of gates
             * [9+] 経由地IDの列挙          list of gate IDs
             */
            setValueResult = cell->setValues(
                stoul(tokens[0]), stoul(tokens[1]),
                _str2volume(tokens[6]), VehicleType(tokens[7]), gates);
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 作成したcellをtableに追加する
        // Add generated cell to table
        if (setValueResult)
        {
            const auto requested = cell->vehicleType();
            if (requested.category() == VehicleCategory::EV)
            {
                auto* property = AppMates::getVehicleTypeManager().findProperty(requested);
                if (!property || (gv.getFlag("FLAG_GEN_EV")
                                  && !dynamic_cast<VehicleEVTypeProperty*>(property)))
                {
                    _reportInputError(
                        fname, lineNumber, "vehicleType", requested.toString(),
                        property ? "expected EV properties" : "undefined EV type");
                }
            }
            if (!_hasInputErrors && cell->volume() > 0 && !_roadMap->csNodes().empty())
            {
                _checkStationAccess(fname, lineNumber, *cell);
            }
            _generator->addGTCellToTable(type, cell);
        }
        else
        {
            cerr << "WARNING: Unknown error occurred in GeneratingTable"
                 << "[type=" << toUnderlying(type) << "]" << endl
                 << "line: " << endl
                 << "  " << line << endl;
            delete cell;
        }
    }
    fin.close();

    // テーブルををソートする
    // sort table
    _generator->sortGeneratingTable(type);

    ss << "done";
    amu::msg::status(cout, ss.str());
    return;
}

//======================================================================
void VehicleGeneratorBuilder::_checkStationAccess(
    const string& file, size_t line, const GeneratingTableCell& cell)
{
    // 検査済みの発着点・施設形状を使う。構内で発着するだけなら通過しない。
    // Endpoints and station geometry are validated. Ending at the CS needs no passage.
    using Ends = vector<const Intersection*>;
    auto check = [&](const Intersection* endpoint, bool origin, const Ends& other) {
        if (!endpoint || endpoint->numNexts() != 1) return;
        auto* cs = dynamic_cast<const CSNodeFast*>(endpoint->next(0));
        if (!cs || cs->allowsPassage()) return;
        const int side = cs->direction(endpoint);
        const int entry = origin ? side : 1 - side;
        if (cs->numIn(entry) == 0 || cs->numOut(1 - entry) == 0) return;
        if (cell.gates().size() == 2
            && all_of(other.begin(), other.end(), [&](const Intersection* node) {
                   return node == cs || node == endpoint;
               })) return;
        if (!_reportedAccess.emplace(endpoint->id(), origin).second) return;
        cerr << "WARNING: " << file << ":" << line << ": "
             << AppMates::getGVManager().getString("CS_LIST_FILE")
             << " line " << cs->csListLine() << " CS[" << cs->id() << "] policy="
             << (cs->passagePolicy() == CSNodeBase::PassagePolicy::Auto ? "AUTO" : "FORBID")
             << " blocks non-charging passage: endpoint=" << endpoint->id()
             << " direction=" << (origin ? "outbound" : "inbound") << endl;
    };

    // 抽選せず、正の重みを持つ候補だけを調べる。ペアの組合せを保つ。
    // Inspect positive weights without drawing or mixing paired demand.
    if (cell.hasPairedODs())
    {
        for (auto* pair : _generator->odGroup(GroupingType::PAIR, cell.origin())->pairs())
        {
            if (pair->weight() <= 0) continue;
            check(pair->start(), true, {pair->goal()});
            check(pair->goal(), false, {pair->start()});
        }
        return;
    }
    auto ends = [&](const string& id, bool grouped, GroupingType kind) {
        Ends result;
        if (!grouped)
        {
            result.push_back(id == "******" ? nullptr : _roadMap->intersection(id));
        }
        else
        {
            for (auto* member : _generator->odGroup(kind, id)->solos())
            {
                if (member->weight() > 0) result.push_back(member->node());
            }
        }
        return result;
    };
    const Ends starts = ends(cell.origin(), cell.hasGroupedOrigins(), GroupingType::START);
    const Ends goals = ends(cell.destination(), cell.hasGroupedDestinations(), GroupingType::GOAL);
    for (auto* node : starts) check(node, true, goals);
    for (auto* node : goals) check(node, false, starts);
}

//======================================================================
double VehicleGeneratorBuilder::_str2volume(string str) const
{
    return stod(str)
           * AppMates::getGVManager().getNumeric("TABLED_OD_FACTOR");
}

//======================================================================
ODNode* VehicleGeneratorBuilder::_checkedEndpoint(
    const string& file, size_t line, const string& value, bool origin)
{
    ODNode* node = nullptr;
    if (validId(value, NUM_FIGURE_FOR_INTERSECTION))
    {
        node = dynamic_cast<ODNode*>(_roadMap->intersection(
            formatId(value, NUM_FIGURE_FOR_INTERSECTION)));
    }
    if (!node || (origin ? _generator->getStartLevel(node)
                         : _generator->getGoalLevel(node)) < 0)
    {
        _reportInputError(file, line, origin ? "origin" : "destination", value,
                          origin ? "expected an OD node with an outgoing lane"
                                 : "expected an OD node with an incoming lane");
        return nullptr;
    }
    return node;
}

//======================================================================
bool VehicleGeneratorBuilder::_readGates(
    const string& file, size_t line, GeneratingTableType type,
    const vector<string>& tokens, GeneratingTableCell* cell,
    vector<string>& gates)
{
    const bool grouped = type == GeneratingTableType::GROUP;
    const bool fixed   = type == GeneratingTableType::FIXED;
    const size_t countColumn = grouped ? 8 : (fixed ? 4 : 6);
    int count;
    if (tokens.size() <= countColumn
        || !readCount(tokens[countColumn], count)
        || static_cast<size_t>(count) != tokens.size() - countColumn - 1)
    {
        _reportInputError(file, line, "waypointCount",
                          tokens.size() > countColumn ? tokens[countColumn] : "<missing>",
                          "expected a nonnegative count matching the waypoint list");
        return false;
    }

    const string& start = tokens[grouped ? 3 : (fixed ? 1 : 2)];
    const string& goal  = tokens[grouped ? 5 : (fixed ? 2 : 3)];
    auto mode = [&](size_t col) {
        if (!grouped || tokens[col] == "N" || tokens[col] == "n") return 'N';
        if (tokens[col] == "G" || tokens[col] == "g") return 'G';
        if (tokens[col] == "P" || tokens[col] == "p") return 'P';
        _reportInputError(file, line, col == 2 ? "originMode" : "destinationMode",
                          tokens[col], "expected N, G or P");
        return 'N';
    };
    const char from = mode(2), to = mode(4);
    auto lookup = [&](GroupingType kind, const string& field, const string& value) {
        ODNodeGroup* group = nullptr;
        if (validId(value, NUM_FIGURE_FOR_OD_GROUP))
        {
            group = _generator->odGroup(kind, formatId(value, NUM_FIGURE_FOR_OD_GROUP));
        }
        if (!group || !group->hasUsableWeight())
        {
            _reportInputError(file, line, field, value,
                              "group missing, wrong kind or unusable weight");
        }
        return group;
    };

    // P は両端に同じグループを指定する。抽選自体は生成時まで行わない。
    // Paired demand uses one group at both ends. Do not draw during validation.
    if (from == 'P' || to == 'P')
    {
        cell->setHasPairedODs(true);
        lookup(GroupingType::PAIR, "pair", start);
        if (from != 'P' || to != 'P' || !validId(start, NUM_FIGURE_FOR_OD_GROUP)
            || !validId(goal, NUM_FIGURE_FOR_OD_GROUP)
            || formatId(start, NUM_FIGURE_FOR_OD_GROUP)
                   != formatId(goal, NUM_FIGURE_FOR_OD_GROUP))
        {
            _reportInputError(file, line, "pair",
                              tokens[2] + "," + start + "," + tokens[4] + "," + goal,
                              "expected P on both sides with matching group IDs");
        }
    }
    else
    {
        const bool random = to == 'N' && goal == "******";
        auto checkRandom = [&](ODNode* node) {
            if (random && node && !_generator->randomGoalWeight(node))
            {
                _reportInputError(file, line, "destination", goal,
                                  "no usable destination weight from " + node->id());
            }
        };
        if (from == 'G')
        {
            cell->setHasGroupedOrigins(true);
            auto* group = lookup(GroupingType::START, "originGroup", start);
            if (random && group)
            {
                for (auto member : group->solos())
                {
                    if (member->weight() > 0) checkRandom(member->node());
                }
            }
        }
        else
        {
            checkRandom(_checkedEndpoint(file, line, start, true));
        }
        if (to == 'G')
        {
            cell->setHasGroupedDestinations(true);
            lookup(GroupingType::GOAL, "destinationGroup", goal);
        }
        else if (!random)
        {
            _checkedEndpoint(file, line, goal, false);
        }
    }

    // エラーのある行も他の項目を検査する。入力不備時には生成器を返さない。
    // Check the rest of the row even on errors. Setup discards the generator.
    auto normalized = [](const string& value) {
        return validId(value, NUM_FIGURE_FOR_INTERSECTION)
                   ? formatId(value, NUM_FIGURE_FOR_INTERSECTION) : value;
    };
    gates.push_back(normalized(start));
    for (size_t i = countColumn + 1; i < tokens.size(); ++i)
    {
        gates.push_back(normalized(tokens[i]));
        if (!validId(tokens[i], NUM_FIGURE_FOR_INTERSECTION)
            || !_roadMap->intersection(gates.back()))
        {
            _reportInputError(file, line, "waypoint[" + to_string(i - countColumn)
                              + "]", tokens[i], "expected an intersection");
        }
    }
    gates.push_back(normalized(goal));
    return true;
}

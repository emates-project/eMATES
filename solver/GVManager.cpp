/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
/**
 * @file GVManager.cpp
 */
#include "GVManager.hpp"
#include "CustomMessage.hpp"
#include "io/GVReader.hpp"
#include <AmuConverter.hpp>
#include <AmuStringOperator.hpp>
#include <algorithm>
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <sstream>
#include <sys/stat.h>
#ifdef _WIN32
#include <cstring>
#endif
#include <typeinfo>
#include <vector>

using namespace std;
using namespace amu::string_operator;

namespace
{
    bool sameFile(const string& a, const string& b)
    {
        if (a == b) return true;
#ifdef _WIN32
        char x[_MAX_PATH], y[_MAX_PATH];
        return _fullpath(x, a.c_str(), sizeof(x)) && _fullpath(y, b.c_str(), sizeof(y))
            && _stricmp(x, y) == 0;
#else
        struct stat x, y;
        const auto match = [&](const string& first, const string& second) {
            return stat(first.c_str(), &x) == 0 && stat(second.c_str(), &y) == 0
                && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
        };
        if (match(a, b)) return true;
        // 新規ファイルは親ディレクトリの別名も検出する。
        // Compare the parent directories as well when the file does not exist yet.
        const auto i = a.rfind('/'), j = b.rfind('/');
        return a.substr(i + 1) == b.substr(j + 1)
            && match(i == string::npos ? "." : a.substr(0, i + 1),
                     j == string::npos ? "." : b.substr(0, j + 1));
#endif
    }
}

void GVManager::requireDistinctFile(const string& key) const
{
    const auto path = getString(key);
    for (const auto& item : _strings)
    {
        const auto& other = item.first;
        if (other != key && other.size() >= 5
            && other.compare(other.size() - 5, 5, "_FILE") == 0
            && sameFile(path, item.second))
        {
            cerr << "ERROR: " << key << " requires a distinct file from "
                 << other << " - " << path << endl;
            exit(EXIT_FAILURE);
        }
    }
}

//======================================================================
GVManager::GVManager()
{
    _maxTime = 0;
    _strings.clear();
    _numerics.clear();
    _flags.clear();
    _className = typeid(this).name();
#ifdef MANAGER_DEBUG
    ostringstream oss;
    oss << _className << " constructed." << endl;
    amu::msg::status(cout, oss.str());
#endif //MANAGER_DEBUG
}

//==============================================================================
bool GVManager::setNewString(const std::string& key, const std::string& value)
{
    // キーを探し，重複がなければ設定
    // Find the key and set if there are no duplicates
    if (!_isStringKeyFound(key))
    {
        _strings.emplace(key, value);
        return true;
    }
    else
    {
        return false;
    }
}

//==============================================================================
void GVManager::_updateLaneChange(const std::string& key, double value)
{
    if (key == "LMRS_DISTANCE_M") _laneChange.distanceM = value;
    else if (key == "LMRS_TIME_S") _laneChange.timeS = value;
    else if (key == "LMRS_MIN_HEADWAY_S") _laneChange.minHeadwayS = value;
    else if (key == "LMRS_MAX_HEADWAY_S") _laneChange.normalHeadwayS = value;
    else if (key == "LMRS_RELAXATION_S") _laneChange.relaxationS = value;
    else if (key == "LMRS_SYNC") _laneChange.sync = value;
    else if (key == "LMRS_COOP") _laneChange.coop = value;
}

bool GVManager::setNewNumeric(const std::string& key, const double value)
{
    // キーを探し，重複がなければ設定
    // Find the key and set if there are no duplicates
    if (!_isNumericKeyFound(key))
    {
        _numerics.emplace(key, value);
        _updateLaneChange(key, value);
        return true;
    }
    else
    {
        return false;
    }
}

//==============================================================================
bool GVManager::setNewNumeric(const std::string& key, const int value)
{
    return setNewNumeric(key, (double)value);
}

//==============================================================================
bool GVManager::setNewFlag(const std::string& key, const bool value)
{
    // キーを探し，重複がなければ設定
    // Find the key and set if there are no duplicates
    if (!_isFlagKeyFound(key))
    {
        _flags.emplace(key, value);
        return true;
    }
    else
    {
        return false;
    }
}

//==============================================================================
bool GVManager::resetString(const std::string& key, const std::string& value)
{
    _strings[key] = value;
    return true;
}

//==============================================================================
bool GVManager::resetNumeric(const std::string& key, const double value)
{
    _numerics[key] = value;
    _updateLaneChange(key, value);
    return true;
}

//==============================================================================
bool GVManager::resetNumeric(const std::string& key, const int value)
{
    return resetNumeric(key, (double)value);
}

//==============================================================================
bool GVManager::resetFlag(const std::string& key, const bool value)
{
    _flags[key] = value;
    return true;
}

//==============================================================================
bool GVManager::resetMaxTime(const unsigned long maxTime)
{
    _maxTime = maxTime;
    return true;
}

//==============================================================================
bool GVManager::setVariablesFromFile()
{
    GVReader reader;
    return reader.readGV(this);
}

//==============================================================================
string GVManager::stripDataDir(const std::string& filename) const
{
    string dataDir = getString("DATA_DIRECTORY");

    if (filename.find(dataDir) != 0)
    {
        ostringstream sse;
        sse << "GVManager::stripDataDir - " << "file (" << filename
            << ") doesn't begin with" << "dataDir (" << dataDir << ")." << endl;
        amu::msg::error(sse.str());
        exit(EXIT_FAILURE);
    }

    return filename.substr(dataDir.size());
}
//==============================================================================
void GVManager::print(ostream& out)
{
    amu::msg::title(out, "Global Variables");
    ostringstream oss;
    if (_maxTime >= 100)
    {
        oss << "MAX_TIME=" << _maxTime << endl;
    }

    // key順で表示するためにmapにコピーしソートする
    // Copy to map and sort to display in key order
    map<string, bool>   mapFlags(_flags.begin(), _flags.end());
    map<string, double> mapNumerics(_numerics.begin(), _numerics.end());
    map<string, string> mapStrings(_strings.begin(), _strings.end());

    for (auto itr : mapFlags)
    {
        oss << itr.first << "=" << (itr.second ? "true" : "false") << endl;
    }
    for (auto itr : mapNumerics)
    {
        oss << itr.first << "=" << itr.second << endl;
    }
    for (auto itr : mapStrings)
    {
        oss << itr.first << ":" << itr.second << endl;
    }
    amu::msg::message(out, oss.str());
}

//==============================================================================
bool GVManager::_isStringKeyFound(const std::string& key) const
{
    if (_strings.find(key) != _strings.end())
    {
        return true;
    }
    return false;
}

//==============================================================================
bool GVManager::_isNumericKeyFound(const std::string& key) const
{
    if (_numerics.find(key) != _numerics.end())
    {
        return true;
    }
    return false;
}

//==============================================================================
bool GVManager::_isFlagKeyFound(const std::string& key) const
{
    if (_flags.find(key) != _flags.end())
    {
        return true;
    }
    return false;
}

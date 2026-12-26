/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleTypeBuilder.cpp
 */
#include "VehicleTypeBuilder.hpp"
#include "../AppMates.hpp"
#include "../CustomMessage.hpp"
#include "../EVDrivetrain.hpp"
#include "../GVManager.hpp"
#include "../VehicleTypeManager.hpp"
#include "../VehicleEVTypeProperty.hpp"
#include <AmuStringOperator.hpp>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using namespace amu::string_operator;

//======================================================================
namespace
{
    bool readCapacityJ(istream& row, double& capacityJ)
    {
        double kWh;
        if (!(row >> kWh) || !(row >> ws).eof()) return false;
        capacityJ = kWh * 3600000.0;
        return isfinite(capacityJ) && capacityJ > 0;
    }
}

//======================================================================
bool VehicleTypeBuilder::buildVehicleTypes(VehicleTypeManager* vtm)
{
    GVManager& gv    = AppMates::getGVManager();
    string     fname = gv.getString("VEHICLE_FAMILY_FILE");

    ostringstream ss;
    ss << "read vehicle type file (" << gv.stripDataDir(fname)
       << ") ... ";

    ifstream fin(fname.c_str(), ios::in);
    if (!fin)
    {
        ss << "not found";
        amu::msg::status(cout, ss.str());
        return true;
    }
    amu::msg::status(cout, ss.str());

    string line;
    unsigned int number = 0;
    while (getline(fin, line))
    {
        ++number;
        // Keep embedded whitespace in numeric fields so "5 4" cannot become 54 kWh.
        getSubstantialString(&line, '#');
        if (line.find_first_not_of(" \t\r\n\f\v") == string::npos) continue;
        vector<string> tokens;
        getTokens(&tokens, line, ',');

        if (tokens.size() != 10 && tokens.size() != 11
            && tokens.size() != 16 && tokens.size() != 17) // [EV]
        {
            ostringstream ssw;
            ssw << "invalid vehicle type format - " << line;
            amu::msg::warn(ssw.str());
            continue;
        }

        int         index = 0;
        getAdjustString(&tokens[index]);
        VehicleType type(tokens[index]);
        index++;
        double bodyLength = stof(tokens[index]);
        index++;
        double bodyWidth = stof(tokens[index]);
        index++;
        double bodyHeight = stof(tokens[index]);
        index++;
        int bodyArticulation = 1;
        if (tokens.size() == 11
            || tokens.size() == 17) // [EV]
        {
            bodyArticulation = stoi(tokens[index]);
            if (bodyArticulation < 0 || bodyArticulation > 3)
            {
                ostringstream ssw;
                ssw << "invalid vehicle type format - " << line << endl
                    << "bodyArticulation must be 1, 2, or 3";
                amu::msg::warn(ssw.str());
                bodyArticulation = 1;
            }
            index++;
        }

        double bodyWeight = stof(tokens[index]);
        index++;

        double maxAcceleration = stof(tokens[index]);
        index++;
        double maxDeceleration = stof(tokens[index]);
        index++;

        double bodyColorR = stof(tokens[index]);
        index++;
        double bodyColorG = stof(tokens[index]);
        index++;
        double bodyColorB = stof(tokens[index]);
        index++;

        VehicleTypeProperty* property;
        if (gv.getFlag("FLAG_GEN_EV") && type.category() == VehicleCategory::EV)
        { // [EV]
          double batteryCapacityWs;
          istringstream capacity(index < tokens.size() ? tokens[index] : "");
          if (!readCapacityJ(capacity, batteryCapacityWs))
          {
              cerr << "ERROR: " << fname << ":" << number
                   << ": expected a finite positive nominal EV capacity [kWh]\n";
              return false;
          }
          index++;
          double frontalProjectedArea = stof(tokens[index]);
          index++;
          double coeffDrag             = stof(tokens[index]);
          index++;
          double coeffRollingFriction  = stof(tokens[index]);
          index++;
          // Retain the historical single-precision input for the fallback efficiency.
          istringstream efficiency(tokens[index]);
          float mechanicalLoss;
          if (!(efficiency >> mechanicalLoss) || !(efficiency >> ws).eof()
              || !(mechanicalLoss > 0 && mechanicalLoss <= 1))
          {
              cerr << "ERROR: " << fname << ":" << number
                   << ": expected drive efficiency in (0, 1]\n";
              return false;
          }
          index++;
          double finalGearRatio       = stof(tokens[index]);
          index++;

          property = new VehicleEVTypeProperty(
              type, bodyLength, bodyWidth, bodyHeight, bodyWeight,
              bodyArticulation, maxAcceleration, maxDeceleration,
              bodyColorR, bodyColorG, bodyColorB,
              batteryCapacityWs,
              frontalProjectedArea,
              coeffDrag,
              coeffRollingFriction,
              mechanicalLoss,
              finalGearRatio);
        }
        else
        { // ガソリン車
          property = new VehicleTypeProperty(
              type, bodyLength, bodyWidth, bodyHeight, 0.0,
              bodyArticulation, maxAcceleration, maxDeceleration,
              bodyColorR, bodyColorG, bodyColorB);

        }
        vtm->addProperty(property);
    }
    fin.close();

    ss << "done";
    amu::msg::status(cout, ss.str());
    return true;
}

//======================================================================
template <class Parse>
static bool readEVRows(const string& path, Parse parse)
{
    errno = 0;
    ifstream input(path);
    if (!input)
    {
        if (errno == ENOENT) return true;
        cerr << "ERROR: " << path << ": cannot open EV settings file\n";
        return false;
    }

    string line;
    unsigned int number = 0;
    while (getline(input, line))
    {
        ++number;
        istringstream row(line.substr(0, line.find('#')));
        row >> ws;
        if (row.eof()) continue;

        string key;
        getline(row, key, ',');
        key.erase(key.find_last_not_of(" \t\r") + 1);
        if (const char* reason = parse(key, row))
        {
            cerr << "ERROR: " << path << ":" << number << ": " << reason
                 << " - " << line << '\n';
            return false;
        }
    }
    if (input.bad())
    {
        cerr << "ERROR: " << path << ": cannot read EV settings file\n";
        return false;
    }
    return true;
}

//======================================================================
bool VehicleTypeBuilder::readEVSettings(VehicleTypeManager& types) const
{
    // 登録済みのEV車種IDだけを許可し、全行の検証後に適用する。
    // Resolve canonical EV IDs and validate all files before applying them.
    const auto& gv = AppMates::getGVManager();
    map<string, VehicleEVTypeProperty*> evs;
    for (const auto& entry : types.properties())
    {
        if (entry.first.category() == VehicleCategory::EV)
        {
            auto* ev = dynamic_cast<VehicleEVTypeProperty*>(entry.second);
            if (!ev)
            {
                cerr << "ERROR: expected EV properties for vehicleType="
                     << entry.first << endl;
                return false;
            }
            evs.emplace(entry.first.toString(), ev);
        }
    }

    map<string, double> capacities;
    const auto battery = [&](const string& key, istream& row) -> const char* {
        const auto ev = evs.find(key);
        if (ev == evs.end()) return "unknown EV type";
        double usableJ;
        if (!readCapacityJ(row, usableJ) || usableJ > ev->second->nominalBatteryCapacityWs())
        {
            return "expected a finite usable capacity [kWh] in (0, nominal]";
        }
        if (!capacities.emplace(key, usableJ).second) return "duplicate EV battery setting";
        return nullptr;
    };
    if (!readEVRows(gv.getString("EV_BATTERY_FILE"), battery)) return false;

    map<string, ev_energy::AuxiliaryPower> loads;
    const auto auxiliary = [&](const string& key, istream& row) -> const char* {
        if (key != "default" && !evs.count(key)) return "unknown EV type";
        ev_energy::AuxiliaryPower load;
        if (!(row >> load.baseW) || !isfinite(load.baseW) || load.baseW < 0)
        {
            return "expected a finite nonnegative auxiliary load [W]";
        }
        if (!(row >> ws).eof())
        {
            load.split = true;
            if (row.get() != ',' || !(row >> load.hvacW) || !isfinite(load.hvacW)
                || load.hvacW < 0 || !isfinite(load.totalW()) || !(row >> ws).eof())
            {
                return "expected base and HVAC loads [W] with a finite nonnegative sum";
            }
        }
        if (!loads.emplace(key, load).second) return "duplicate EV auxiliary setting";
        return nullptr;
    };
    if (!readEVRows(gv.getString("EV_AUXILIARY_FILE"), auxiliary)) return false;

    const auto path = gv.getString("EV_DRIVETRAIN_FILE");
    map<string, shared_ptr<ev_energy::Drivetrain>> models;
    const auto drivetrain = [&](const string& key, istream& row) -> const char* {
        if (!evs.count(key)) return "unknown EV type";
        string kind, source;
        getline(row >> ws, kind, ',');
        kind.erase(kind.find_last_not_of(" \t\r") + 1);
        double kmh, wheelKW, soc, value;
        for (auto* field : {&kmh, &wheelKW, &soc, &value})
        {
            if (!(row >> *field) || (row >> ws).get() != ',')
            {
                return "expected type,quantity,km/h,absolute wheel kW,SoC,value,source";
            }
        }
        getline(row >> ws, source);
        source.erase(source.find_last_not_of(" \t\r") + 1);
        if (source.empty() || source.find(',') != string::npos)
        {
            return "expected one nonempty source identifier";
        }
        auto& model = models[key];
        if (!model) model = make_shared<ev_energy::Drivetrain>();
        ev_energy::Table* table;
        if (kind == "DRIVE") table = &model->drive;
        else if (kind == "REGEN") table = &model->regen;
        else if (kind == "LIMIT") table = &model->limit;
        else return "expected DRIVE, REGEN or LIMIT";
        if (!table->add(kmh, wheelKW, soc, value, source))
        {
            return "invalid axis or value, duplicate point or inconsistent table source";
        }
        return nullptr;
    };
    if (!readEVRows(path, drivetrain)) return false;
    for (const auto& entry : models)
    {
        auto& model = *entry.second;
        if (!model.drive.prepare() || !model.regen.prepare() || !model.limit.prepare())
        {
            cerr << "ERROR: " << path << ": incomplete drivetrain grid for EV "
                 << entry.first << '\n';
            return false;
        }
    }
    for (const auto& entry : models) evs.at(entry.first)->drivetrain = entry.second;
    for (const auto& value : capacities)
    {
        evs.at(value.first)->usableBatteryCapacityWs = value.second;
    }
    const auto fallback = loads.find("default");
    for (const auto& ev : evs)
    {
        auto value = loads.find(ev.first);
        if (value == loads.end()) value = fallback;
        if (value != loads.end()) ev.second->auxiliaryPower = value->second;
    }
    return true;
}

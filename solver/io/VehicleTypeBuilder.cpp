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
#include <sstream>
#include <string>
#include <vector>

using namespace std;
using namespace amu::string_operator;

//======================================================================
void VehicleTypeBuilder::buildVehicleTypes(VehicleTypeManager* vtm)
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

        if (tokens.size() != 10 && tokens.size() != 11
            && tokens.size() != 16 && tokens.size() != 17) // [EV]
        {
            ostringstream ssw;
            ssw << "invalid vehicle type format - " << line;
            amu::msg::warn(ssw.str());
            continue;
        }

        int         index = 0;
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
          double batteryCapacityWs    = stof(tokens[index]) * 1000 * 3600; // kWh -> Ws
          index++;
          double frontalProjectedArea = stof(tokens[index]);
          index++;
          double coeffDrag             = stof(tokens[index]);
          index++;
          double coeffRollingFriction  = stof(tokens[index]);
          index++;
          double mechanicalLoss       = stof(tokens[index]);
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
    return;
}

//======================================================================
bool VehicleTypeBuilder::readEVAuxiliary(VehicleTypeManager& types) const
{
    const auto path = AppMates::getGVManager().getString("EV_AUXILIARY_FILE");
    errno = 0;
    ifstream input(path);
    if (!input)
    {
        if (errno == ENOENT) return true;
        cerr << "ERROR: " << path << ": cannot open EV auxiliary file\n";
        return false;
    }

    // 登録済みのEV車種IDだけを許可し、全行の検証後に適用する。
    // Resolve canonical EV IDs and validate the entire file before applying it.
    map<string, VehicleEVTypeProperty*> evs;
    for (const auto& entry : types.properties())
    {
        if (entry.first.category() == VehicleCategory::EV)
        {
            evs.emplace(entry.first.toString(), static_cast<VehicleEVTypeProperty*>(entry.second));
        }
    }

    map<string, ev_energy::AuxiliaryPower> loads;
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
        const auto error = [&](const char* reason) {
            cerr << "ERROR: " << path << ":" << number << ": " << reason
                 << " - " << line << '\n';
            return false;
        };
        if (key != "default" && !evs.count(key))
        {
            return error("unknown EV type");
        }
        ev_energy::AuxiliaryPower load;
        if (!(row >> load.baseW) || !isfinite(load.baseW) || load.baseW < 0)
        {
            return error("expected a finite nonnegative auxiliary load [W]");
        }
        if (!(row >> ws).eof())
        {
            load.split = true;
            if (row.get() != ',' || !(row >> load.hvacW) || !isfinite(load.hvacW)
                || load.hvacW < 0 || !isfinite(load.totalW()) || !(row >> ws).eof())
            {
                return error("expected base and HVAC loads [W] with a finite nonnegative sum");
            }
        }
        if (!loads.emplace(key, load).second)
        {
            return error("duplicate EV auxiliary setting");
        }
    }
    if (input.bad())
    {
        cerr << "ERROR: " << path << ": cannot read EV auxiliary file\n";
        return false;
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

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
    // 現行の category-model と旧形式（末尾1桁がモデル）を検査する。
    // Validate category-model and the legacy compact ID before construction.
    bool readFamilyType(const string& token, string& id, VehicleType& type)
    {
        istringstream input(token);
        if (!(input >> id) || !(input >> ws).eof()) return false;
        const size_t sep = id.find('-');
        const bool compact = sep == string::npos;
        const string category = compact
            ? (id == "0" ? "0" : id.substr(0, id.size() - 1)) : id.substr(0, sep);
        const string model = id.substr(compact ? id.size() - 1 : sep + 1);
        auto number = [](const string& text, unsigned int& result) {
            istringstream field(text);
            return text.find_first_not_of("0123456789") == string::npos
                && (field >> result) && field.eof();
        };
        unsigned int code, modelId;
        if (!number(category, code) || !number(model, modelId)) return false;
        auto kind = static_cast<VehicleCategory>(code);
        if (!VehicleType::isValidCategory(kind)) return false;
        type = VehicleType(kind, modelId);
        return true;
    }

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

        // 車種と列数を確定してから省略列の位置とEV専用列を参照する。
        // Resolve category and width before indexing optional or EV fields.
        string id;
        VehicleType type;
        if (!readFamilyType(tokens.front(), id, type))
        {
            cerr << "ERROR: " << fname << ":" << number << ": vehicleType="
                 << tokens.front() << ": invalid category or model ID" << endl;
            return false;
        }
        const bool categoryEV = type.category() == VehicleCategory::EV;
        const bool electric = categoryEV && gv.getFlag("FLAG_GEN_EV");
        const size_t width = tokens.size();
        const bool base = width == 10 || width == 11;
        const bool extended = width == 16 || width == 17;
        auto reject = [&](const string& reason) {
            cerr << "ERROR: " << fname << ":" << number << ": vehicleType=" << id
                 << " columns=" << width << " expected="
                 << (electric ? "16 or 17" : categoryEV ? "10, 11, 16 or 17" : "10 or 11")
                 << ": " << reason << endl;
            return false;
        };
        // EV無効時にもカテゴリ8の旧来の通常車扱いを保つ。
        // With EVs off, category 8 still uses just the common fields.
        if (!(base && !electric) && !(extended && categoryEV))
        {
            return reject("invalid column count for this vehicle type");
        }

        size_t index = 1;
        // 従来の単精度入力を維持し、非有限値や余分な文字を拒否する。
        // Keep the original single precision. Reject nonfinite values and suffixes.
        auto read = [&](float& value) {
            istringstream field(tokens[index++]);
            return (field >> value) && (field >> ws).eof() && isfinite(value);
        };
        float length, widthM, height;
        if (!read(length) || length <= 0 || !read(widthM) || widthM <= 0
            || !read(height) || height <= 0)
        {
            return reject("expected positive length, width and height [m]");
        }
        int cars = 1;
        if (width == 11 || width == 17)
        {
            istringstream count(tokens[index++]);
            if (!(count >> cars) || !(count >> ws).eof())
            {
                return reject("expected an integer bodyArticulation");
            }
            if (cars < 0 || cars > 3)
            {
                ostringstream ssw;
                ssw << "invalid vehicle type format - " << line << endl
                    << "bodyArticulation must be 1, 2, or 3";
                amu::msg::warn(ssw.str());
                cars = 1;
            }
        }
        float mass, accel, decel, r, g, b;
        if (!read(mass) || mass < 0 || (electric && mass == 0))
        {
            return reject(electric ? "expected positive EV mass [kg]"
                                   : "expected nonnegative mass [kg]");
        }
        if (!read(accel) || accel <= 0 || !read(decel) || decel >= 0)
        {
            return reject("expected positive acceleration and negative deceleration [m/s^2]");
        }
        auto color = [&](float& value) {
            return read(value) && value >= 0 && value <= 1;
        };
        if (!color(r) || !color(g) || !color(b))
        {
            return reject("expected RGB components in [0, 1]");
        }

        if (electric)
        {
            double capacityJ;
            istringstream capacity(tokens[index++]);
            if (!readCapacityJ(capacity, capacityJ))
            {
                return reject("expected a finite positive nominal EV capacity [kWh]");
            }
            float area, drag, rolling, efficiency, ratio;
            if (!read(area) || area <= 0)
                return reject("expected positive frontal area [m^2]");
            if (!read(drag) || drag < 0 || !read(rolling) || rolling < 0)
                return reject("expected nonnegative drag and rolling coefficients");
            if (!read(efficiency) || efficiency <= 0 || efficiency > 1)
                return reject("expected drive efficiency in (0, 1]");
            if (!read(ratio) || ratio <= 0)
                return reject("expected positive final gear ratio");

            vtm->addProperty(new VehicleEVTypeProperty(
                type, length, widthM, height, mass, cars, accel, decel, r, g, b,
                capacityJ, area, drag, rolling, efficiency, ratio));
        }
        else
        {
            // 通常車の質量は従来どおり使用しない。 / Preserve the unused mass slot.
            vtm->addProperty(new VehicleTypeProperty(
                type, length, widthM, height, 0.0, cars, accel, decel, r, g, b));
        }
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

/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_VEHICLE_TYPE_INPUT_HPP
#define EMATES_VEHICLE_TYPE_INPUT_HPP
#include "../VehicleType.hpp"
#include <AmuStringOperator.hpp>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

// 現行の category-model と旧形式（末尾1桁がモデル）を検査する。
// Validate category-model and the legacy compact ID before construction.
inline bool readFamilyType(
    const std::string& token, std::string& id, VehicleType& type)
{
    std::istringstream input(token);
    if (!(input >> id) || !(input >> std::ws).eof()) return false;
    const auto sep = id.find('-');
    const bool compact = sep == std::string::npos;
    const std::string category = compact
        ? (id == "0" ? "0" : id.substr(0, id.size() - 1)) : id.substr(0, sep);
    const std::string model = id.substr(compact ? id.size() - 1 : sep + 1);
    auto number = [](const std::string& text, unsigned int& result) {
        std::istringstream field(text);
        return text.find_first_not_of("0123456789") == std::string::npos
            && (field >> result) && field.eof();
    };
    unsigned int code, modelId;
    if (!number(category, code) || !number(model, modelId)) return false;
    auto kind = static_cast<VehicleCategory>(code);
    if (!VehicleType::isValidCategory(kind)) return false;
    type = VehicleType(kind, modelId);
    return true;
}

// 登録前に行全体を検査し、不正な車種があれば行単位で読み飛ばす。
// Validate a whole rule before registering any of its vehicle types.
struct VehicleRuleInput
{
    explicit VehicleRuleInput(const std::string& path) : file(path) {}

    bool next(std::istream& input)
    {
        const char* whitespace = " \t\n\r\f\v";
        while (std::getline(input, line))
        {
            ++lineNumber;
            amu::string_operator::getSubstantialString(&line, '#');
            if (line.find_first_not_of(whitespace) == std::string::npos) continue;
            amu::string_operator::getTokens(&fields, line, ',');
            for (auto& field : fields)
            {
                field.erase(0, field.find_first_not_of(whitespace));
                field.erase(field.find_last_not_of(whitespace) + 1);
            }
            types.clear();
            return true;
        }
        return false;
    }

    bool readTrafficControl(std::size_t sign)
    {
        if (fields.size() <= sign + 1)
        {
            return reject("expected a sign and at least one vehicle type after the IDs");
        }
        if (fields[sign] != "+" && fields[sign] != "-")
        {
            return reject("expected + or - in column " + std::to_string(sign + 1));
        }
        return readTargets(sign);
    }

    bool readRoutingProbability(double& probability)
    {
        if (fields.size() < 4)
        {
            return reject("expected from,to,probability and at least one vehicle type");
        }
        const auto& field = fields[2];
        char* end = nullptr;
        errno = 0;
        const double value = std::strtod(field.c_str(), &end);
        if (field.empty() || end != field.c_str() + field.size()
            || errno == ERANGE || !std::isfinite(value) || value < 0 || value > 1)
        {
            return reject("expected a finite routing probability in [0,1] in column 3");
        }
        if (!readTargets(2)) return false;
        probability = value;
        return true;
    }

    std::vector<std::string> fields;
    std::vector<VehicleType> types;

private:
    // 交差点ID列、規制値1列、対象車種列の順。
    // Each row has intersection IDs, one rule value and vehicle types.
    bool readTargets(std::size_t numIds)
    {
        for (std::size_t i = 0; i < numIds; ++i)
        {
            if (fields[i].empty()
                || fields[i].find_first_not_of("0123456789") != std::string::npos)
            {
                return reject("invalid intersection ID in column " + std::to_string(i + 1));
            }
        }
        for (std::size_t i = numIds + 1; i < fields.size(); ++i)
        {
            VehicleType type;
            std::string id;
            if (!readFamilyType(fields[i], id, type))
            {
                return reject("invalid vehicle type in column " + std::to_string(i + 1));
            }
            types.push_back(type);
        }
        return true;
    }

    bool reject(const std::string& reason) const
    {
        std::cerr << "WARNING: " << file << ":" << lineNumber << ": "
                  << reason << " - " << line << std::endl;
        return false;
    }

    std::string file;
    std::string line;
    std::size_t lineNumber = 0;
};
#endif // EMATES_VEHICLE_TYPE_INPUT_HPP

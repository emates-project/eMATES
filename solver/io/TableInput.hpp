/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_TABLE_INPUT_HPP
#define EMATES_TABLE_INPUT_HPP
#include "../Config.hpp"
#include <AmuStringOperator.hpp>
#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <string>
#include <vector>

namespace table_input
{
// 列の両端のみ空白を除去し、"5 0" が "50" になるのを防ぐ。
// Trim field boundaries only. Never turn "5 0" into "50".
inline bool splitRow(std::string& line, std::vector<std::string>& fields)
{
    const char* whitespace = " \t\n\r\f\v";
    amu::string_operator::getSubstantialString(&line, '#');
    if (line.find_first_not_of(whitespace) == std::string::npos) return false;
    amu::string_operator::getTokens(&fields, line, ',');
    for (auto& field : fields)
    {
        field.erase(0, field.find_first_not_of(whitespace));
        field.erase(field.find_last_not_of(whitespace) + 1);
    }
    return true;
}

// 末尾まで読み、範囲外・非有限の値を拒否する。
// Require a complete finite value in range.
inline bool finiteNumber(const std::string& field, double& number)
{
    char* end;
    errno = 0;
    number = std::strtod(field.c_str(), &end);
    return errno != ERANGE && end != field.c_str()
        && end == field.c_str() + field.size() && std::isfinite(number);
}

// 符号なしの整数 [ms]。各桁を加算する前に上限を検査する。
// Unsigned milliseconds. Check the bound before accumulating each digit.
inline bool milliseconds(const std::string& field, ulint& result)
{
    if (field.empty()) return false;
    ulint value = 0;
    for (const char c : field)
    {
        if (c < '0' || c > '9'
            || value > (std::numeric_limits<ulint>::max() - (c - '0')) / 10)
        {
            return false;
        }
        value = value * 10 + (c - '0');
    }
    result = value;
    return true;
}
}
#endif // EMATES_TABLE_INPUT_HPP

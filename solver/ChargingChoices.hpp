#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace charging_choice
{
    constexpr double maxCost = 1e10;
    enum class Kind { Fast, Destination, External, Direct };

    // 優劣は各戦略の総費用で決め、index から試算済みの経路を取り出す。
    // Index the evaluated plans so selecting one never requires another search.
    struct Option
    {
        Kind kind;
        std::string id;
        double cost;
        std::size_t index;
    };
    using Options = std::vector<Option>;

    // 同じ行動の充電量・経路の違いは1票。急速CSの境界同順位は全て残す。
    // Retain one plan per action, including the entire tie group at the fast-CS cutoff.
    inline Options finalists(const Options& options, std::size_t k)
    {
        Options result;
        std::map<std::pair<Kind, std::string>, std::size_t> seen;
        for (const auto& option : options)
        {
            if (!std::isfinite(option.cost) || option.cost >= maxCost) continue;
            const auto key = std::make_pair(option.kind, option.id);
            auto entry = seen.emplace(key, result.size());
            if (entry.second) result.push_back(option);
            else if (option.cost < result[entry.first->second].cost)
            {
                result[entry.first->second] = option;
            }
        }
        const auto firstAction = std::stable_partition(
            result.begin(), result.end(), [](const Option& plan) { return plan.kind == Kind::Fast; });
        std::stable_sort(result.begin(), firstAction, [](const Option& a, const Option& b) {
            return a.cost < b.cost;
        });
        if (k < static_cast<std::size_t>(firstAction - result.begin()))
        {
            auto cut = result.begin() + k;
            while (k && cut != firstAction && cut->cost == (cut - 1)->cost) ++cut;
            result.erase(cut, firstAction);
        }
        return result;
    }
}

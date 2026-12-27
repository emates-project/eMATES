/* **************************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ************************************************************************** */
#ifndef EMATES_CHARGING_LOGIT_HPP
#define EMATES_CHARGING_LOGIT_HPP

#include "ChargingChoices.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

namespace charging_choice
{
    // finalists() の順序を保つ。先頭の急速CSだけが k 枠を消費する。
    // Keep the order from finalists(). Only the leading fast stations use k slots.
    inline std::vector<double> probabilities(
        const Options& choices, std::size_t k, double temperature)
    {
        if (!k || !(temperature > 0) || !std::isfinite(temperature))
            throw std::invalid_argument("Invalid charging choice parameters");
        if (choices.empty()) return {};

        std::size_t fast = 0;
        while (fast < choices.size() && choices[fast].kind == Kind::Fast) ++fast;
        std::size_t boundary = fast;
        double inclusion = 1;
        if (fast > k)
        {
            // 境界で同額の施設は残り枠を均等に分ける。別の抽選は不要。
            // A uniform subset of tied stations has a constant total weight.
            // Marginalize that subset to avoid a second draw or a scan-order bias.
            boundary = k - 1;
            while (boundary && choices[boundary - 1].cost == choices[k - 1].cost)
                --boundary;
            inclusion = double(k - boundary) / double(fast - boundary);
        }
        double minimum = choices.front().cost;
        for (const auto& choice : choices) minimum = std::min(minimum, choice.cost);

        std::vector<double> weights;
        weights.reserve(choices.size());
        double total = 0;
        for (std::size_t i = 0; i < choices.size(); ++i)
        {
            const double factor = i >= boundary && i < fast ? inclusion : 1;
            const double weight = factor * std::exp((minimum - choices[i].cost) / temperature);
            weights.push_back(weight);
            total += weight;
        }
        for (double& w : weights) w /= total;
        return weights;
    }

    // 候補なし・実行可能な選択肢が1つだけなら抽選しない。
    // Return a pointer into the input. No random draw for zero or one option.
    template <typename Uniform>
    const Option* draw(const Options& choices, std::size_t k, double temperature,
                       Uniform&& uniform)
    {
        if (choices.empty()) return nullptr;
        if (choices.size() == 1) return &choices.front();
        const auto shares = probabilities(choices, k, temperature);
        const double sample = uniform();
        double cumulative = 0;
        const Option* last = nullptr;
        for (std::size_t i = 0; i < shares.size(); ++i)
        {
            if (shares[i] <= 0) continue;
            last = &choices[i];
            cumulative += shares[i];
            if (sample < cumulative) return last;
        }
        // 乱数の上端1と丸め誤差を扱う。確率ゼロの候補は返さない。
        // Cover the endpoint 1 and rounding without selecting a zero-weight option.
        return last;
    }
}
#endif

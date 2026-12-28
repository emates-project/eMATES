#include "../ChargingLogit.hpp"
#include "../EVChargingAction.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <random>

int main()
{
    using namespace charging_choice;
    const Options options {
        {Kind::Fast, "A", 10, 0}, {Kind::Fast, "B", 11, 1},
        {Kind::Fast, "C", 15, 2}, {Kind::Fast, "A", 12, 3},
        {Kind::Fast, "unavailable", maxCost, 4},
        {Kind::Fast, "unknown", std::numeric_limits<double>::quiet_NaN(), 5}
    };
    const auto top = finalists(options, 2);
    std::mt19937 generator(131), replay(131);
    int calls = 0;
    auto sample = [&]() { ++calls; return generator() / 4294967296.0; };
    auto repeat = [&]() { return replay() / 4294967296.0; };
    auto one = finalists(options, 1);
    if (draw({}, 2, 1, sample) || draw(one, 1, 1, sample)->index != 0
        || calls || top.size() != 2)
        return 1;

    const double expected = 1 / (1 + std::exp(-1.));
    const auto shares = probabilities(top, 2, 1);
    if (std::abs(shares.front() - expected) > 1e-12) return 2;
    constexpr int trials = 100000;
    int first = 0;
    for (int i = 0; i < trials; ++i)
    {
        const auto id = draw(top, 2, 1, sample)->index;
        if (id > 1 || draw(top, 2, 1, repeat)->index != id) return 3;
        if (id == 0) ++first;
    }
    std::cout << "A=" << first << " B=" << trials - first << " C=0\n";
    if (std::abs(first / double(trials) - expected) > 0.005 || calls != trials)
        return 4;

    // Uniformly split the last slot across all stations with the boundary cost.
    Options tied {{Kind::Fast, "A", 10, 0}, {Kind::Fast, "B", 11, 1},
                  {Kind::Fast, "C", 11, 2}, {Kind::Fast, "D", 11, 3}};
    const auto group = probabilities(finalists(tied, 2), 2, 1);
    if (group.size() != 4 || std::abs(group[0] - expected) > 1e-12) return 5;
    for (int i = 1; i < 4; ++i)
        if (std::abs(group[i] - (1 - expected) / 3) > 1e-12) return 6;
    tied[0].cost = 11;
    if (probabilities(finalists(tied, 2), 2, 1) != std::vector<double>(4, .25)) return 7;

    Options joint {{Kind::Fast, "A", 1000, 0}, {Kind::Fast, "B", 1000, 1},
                   {Kind::External, "X", 1000, 2}};
    for (double delta : {0., 200.})
    {
        joint[0].cost = joint[1].cost = 1000 + delta;
        const auto p = probabilities(finalists(joint, 2), 2, 100);
        if (p[0] != p[1] || std::abs(p[0] + p[1] - 2 / (2 + std::exp(delta / 100))) > 1e-12)
            return 8;
    }
    joint[0].cost = joint[1].cost = 9999999999.;
    if (draw(joint, 2, 1e-10, [] { return 0.; })->index != 2) return 9;
    joint[0].cost = 0.;
    if (draw(joint, 2, 1e-10, [] { return 1.; })->index != 0) return 10;
    const charging_action::Rates rates {1./3, 50, 120};
    if (rates.total(1000, 600, 0, 0, 0, 0) != 1200
        || rates.total(0, 0, 120, 0, 0, 3.6e6) != 50) return 11;
    for (double local : {1000., 1200.})
        for (double outside : {1000., 1200.})
        {
            const Options pair {{Kind::Fast, "A", local, 0},
                                {Kind::External, "X", outside, 1}};
            const double expected = 1 / (1 + std::exp((local - outside) / 100));
            if (std::abs(probabilities(pair, 1, 100)[0] - expected) > 1e-12) return 12;
        }
    const Options none {{Kind::External, "X", maxCost, 0}};
    const int before = calls;
    if (draw(finalists(none, 1), 1, 100, sample) || before != calls) return 13;
    // Manual calibration example. Re-expressing all costs and T in minutes
    // preserves the initial odds. A separate direct option changes the share.
    const Options fast {{Kind::Fast, "A", 600, 0}, {Kind::Fast, "B", 660, 1}};
    const double t = 60 / std::log(4.);
    const auto pair = finalists(fast, 2);
    const auto low = [&](double temp) { return probabilities(pair, 2, temp)[0]; };
    if (std::abs(low(43.280851) - .8) > 1e-8 || std::abs(low(t) - .8) > 1e-12
        || !(low(30) > low(t) && low(t) > low(60) && low(60) > low(120))) return 14;
    if (std::abs(probabilities(top, 2, t / 60)[0] - low(t)) > 1e-12) return 15;
    auto withDirect = fast;
    withDirect.push_back({Kind::Direct, "", 600, 2});
    const auto three = probabilities(finalists(withDirect, 2), 2, t);
    if (three.size() != 3 || std::abs(three[0] - 4./9) > 1e-12
        || std::abs(three[1] - 1./9) > 1e-12 || three[0] != three[2]) return 16;
    return 0;
}

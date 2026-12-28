#include "../ODWeightDraw.hpp"
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <vector>

static void check(const std::vector<double>& weights, double unit, int expected)
{
    double total = 0;
    for (double weight : weights) total += weight;
    ODWeightDraw draw(total, unit);
    int found = -1;
    for (size_t i = 0; i < weights.size(); ++i)
    {
        if (!draw.selects(weights[i])) continue;
        if (found != -1) std::exit(1);
        found = static_cast<int>(i);
    }
    if (found != expected)
    {
        std::cerr << "draw " << unit << " expected " << expected
                  << " got " << found << '\n';
        std::exit(1);
    }
}

int main()
{
    for (int w : {1, 2})
    {
        const double weight = w;
        for (int i = 0; i < 3 * w; ++i)
        {
            check({weight, weight, weight}, i / (3.0 * w), i / w);
        }
    }
    for (int i = 0; i < 3; ++i)
    {
        check({1, 0, 2}, i / 3.0, i == 0 ? 0 : 2);
        check({2, 0, 1}, i / 3.0, i == 2 ? 2 : 0);
    }
    for (double unit : {0.0, 0.5, 1.0})
    {
        check({}, unit, -1);
        check({0, 0}, unit, -1);
        check({5}, unit, 0);
        check({0, 2, 0}, unit, 1);
    }
    check({std::sqrt(2.0), 1}, 0.57, 0);
    check({std::sqrt(2.0), 1}, 0.60, 1);
    check({std::sqrt(2.0), 1, 0}, 1.0, 1);
}

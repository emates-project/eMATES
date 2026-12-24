#include "../RoutingProbability.hpp"
#include <iostream>

int main()
{
    const VehicleType car(VehicleCategory::PASSENGER, 1);
    const VehicleType other(VehicleCategory::PASSENGER, 0);
    const VehicleType bus(VehicleCategory::BUS, 1);

    int failures = 0;
    // Check exact values even in Release. Aggregation selects an input value.
    auto check = [&](const char* name, double actual, double expected) {
        if (actual != expected)
        {
            std::cerr << name << ": expected " << expected << ", got "
                      << actual << std::endl;
            ++failures;
        }
    };

    auto merge = [](RoutingProbability left, const RoutingProbability& right) {
        left.addProbability(right);
        return left;
    };

    RoutingProbability low, high, empty;
    low.addProbability(car, 0.2);
    low.addProbability(other, 0.9);
    high.addProbability(car, 0.8);
    high.addProbability(bus, 0.6);

    const auto combined = merge(low, high);
    check("low then high", combined.probability(car), 0.2);
    check("high then low", merge(high, low).probability(car), 0.2);
    check("same value", merge(low, low).probability(car), 0.2);
    check("different model", combined.probability(other), 0.9);
    check("different category", combined.probability(bus), 0.6);
    check("source unchanged", high.probability(car), 0.8);
    check("missing type", empty.probability(car), 1.0);
    check("empty left", merge(empty, low).probability(car), 0.2);
    check("empty right", merge(low, empty).probability(car), 0.2);

    RoutingProbability zero, one;
    zero.addProbability(car, 0.0);
    one.addProbability(car, 1.0);
    check("zero then one", merge(zero, one).probability(car), 0.0);
    check("one then zero", merge(one, zero).probability(car), 0.0);
    check("left grouping", merge(merge(high, low), one).probability(car), 0.2);
    check("right grouping", merge(high, merge(low, one)).probability(car), 0.2);

    // Direct registration still replaces an earlier value for the same type.
    low.addProbability(car, 0.8);
    check("replacement", low.probability(car), 0.8);
    return failures == 0 ? 0 : 1;
}

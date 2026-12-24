#include "../VehicleRestriction.hpp"
#include <initializer_list>
#include <iostream>

namespace
{
    VehicleRestriction rule(
        std::initializer_list<VehicleType> allow,
        std::initializer_list<VehicleType> deny = {})
    {
        VehicleRestriction result;
        for (const auto& type : allow)
        {
            result.addAllowedVehicleType(type);
        }
        for (const auto& type : deny)
        {
            result.addDeniedVehicleType(type);
        }
        return result;
    }

    VehicleRestriction combine(
        VehicleRestriction first, const VehicleRestriction& second)
    {
        first.addPermission(second);
        return first;
    }
}

int main()
{
    const VehicleType a(VehicleCategory::PASSENGER, 0);
    const VehicleType b(VehicleCategory::PASSENGER, 1);
    const VehicleType ev(VehicleCategory::EV, 1);
    const VehicleType unlisted(VehicleCategory::BUS, 0);

    // An allow list takes precedence only within the same rule.
    const auto mixed = rule({a}, {a, b});
    if (!mixed.permitsPassing(a) || mixed.permitsPassing(b)
        || mixed.permitsPassing(unlisted))
    {
        std::cerr << "Incorrect precedence within one rule\n";
        return 1;
    }

    VehicleRestriction aggregate;
    aggregate.addPermission(rule({a, a}));
    if (aggregate.allowedVehicleTypes().size() != 1)
    {
        std::cerr << "Duplicate vehicle type in the aggregate\n";
        return 1;
    }
    aggregate.addPermission(rule({ev}));
    if (!aggregate.deniesAll() || rule({}).deniesAll())
    {
        std::cerr << "An empty intersection must differ from no restrictions\n";
        return 1;
    }

    const VehicleRestriction rules[] = {
        rule({}), rule({a}), rule({ev}), rule({a, b}), rule({b, ev}),
        rule({}, {a}), rule({}, {b, ev}), rule({}, {a, a}), rule({b, b}), mixed
    };

    // Includes unrestricted segments, both orders, and aggregating an
    // already empty intersection with a new allow list at the next rank.
    for (const auto& x : rules)
    {
        for (const auto& y : rules)
        {
            const auto xy = combine(x, y);
            for (const auto& z : rules)
            {
                const auto left  = combine(xy, z);
                const auto right = combine(x, combine(y, z));
                for (const auto& type : {a, b, ev, unlisted})
                {
                    const bool expected = x.permitsPassing(type)
                        && y.permitsPassing(type) && z.permitsPassing(type);
                    if (left.permitsPassing(type) != expected
                        || right.permitsPassing(type) != expected)
                    {
                        std::cerr << "Rules " << (&x - rules) << ", "
                                  << (&y - rules) << ", " << (&z - rules)
                                  << " disagree for " << type << '\n';
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

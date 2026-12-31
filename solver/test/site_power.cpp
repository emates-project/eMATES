/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#include "../SitePower.hpp"
#include "charging_fixture.hpp"

using namespace charging_test;

int main()
{
    Checks check;
    using site_power::allocate;
    const std::vector<double> pair{60, 60};
    check.expect(allocate({60}, 90) == std::vector<double>{60}, "single port");
    check.expect(allocate(pair, 90) == std::vector<double>({45, 45}), "equal shares");
    check.expect(allocate({20, 60}, 90) == std::vector<double>({20, 60}), "acceptance limit");
    check.expect(allocate({60, 20}, 90) == std::vector<double>({60, 20}), "reverse order");
    check.expect(allocate(pair) == pair, "unlimited");
    check.expect(allocate(pair, 0) == std::vector<double>({0, 0}), "paused");
    check.expect(allocate({60, 5, 0, 15, 60}, 90)
                 == std::vector<double>({35, 5, 0, 15, 35}), "redistribution in stages");
    check.expect(allocate({}, 40).empty(), "empty station");
    return check.failures ? 1 : 0;
}

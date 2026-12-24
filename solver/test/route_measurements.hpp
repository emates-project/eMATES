#ifndef EMATES_TEST_ROUTE_MEASUREMENTS_HPP
#define EMATES_TEST_ROUTE_MEASUREMENTS_HPP

#include "../Intersection.hpp"
#include "../Section.hpp"
#include <cstddef>
#include <vector>

namespace route_test
{
    using Path = std::vector<const Intersection*>;

    // Measure the physical path independently of the routing links.
    inline double metres(const Path& path, std::size_t last)
    {
        double length = 0;
        for (std::size_t i = 1; i <= last; ++i)
        {
            const auto* in = path[i - 1]->nextSection(path[i]);
            length += in->length();
            if (i < last)
            {
                const auto* out = path[i]->nextSection(path[i + 1]);
                length += path[i]->length(path[i]->direction(in), path[i]->direction(out));
            }
        }
        return length;
    }

    // Before the first observation window closes, each section uses its speed limit.
    inline double seconds(const Path& path, std::size_t last, double offset)
    {
        double time = 0;
        for (std::size_t i = 1; i <= last; ++i)
        {
            const auto* section = path[i - 1]->nextSection(path[i]);
            const bool up = section->isUp(path[i - 1], path[i]);
            time += (section->length() - (i == 1 ? offset : 0)) * 3.6 / section->speedLimit(up);
        }
        return time;
    }
}

#endif

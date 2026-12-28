#include "../io/RoadMapBuilder.hpp"
#include <iostream>

int main()
{
    RoadMapBuilder builder;
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        if (builder.intersectionBuilder("000999")
            || !builder.intersectionBuilders().empty())
        {
            std::cerr << "Missing intersection lookup changed the registry\n";
            return 1;
        }
        if (builder.sectionBuilder("000001000999")
            || !builder.sectionBuilders().empty())
        {
            std::cerr << "Missing section lookup changed the registry\n";
            return 1;
        }
    }
    return 0;
}

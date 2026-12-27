#include "../AppCalc.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../Lane.hpp"
#include "../RoadMap.hpp"
#include "../RouterManager.hpp"
#include "../RoutingLink.hpp"
#include "../RoutingNetwork.hpp"
#include "../RoutingNode.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include <AmuConverter.hpp>
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <map>
#include <sstream>
#include <string>

namespace
{
    struct Check
    {
        const Section* section;
        bool up;
        double kmh;
    };

    class SpeedLimitsDriver : public AppCalc
    {
    public:
        bool check(std::istream& input)
        {
            // Query entry times before advancing the clock. Only off-step
            // times are exclusive to the EV forecast.
            std::multimap<ulint, Check> live;
            auto& clock = getTimeManager();
            std::string row;
            while (input >> row)
            {
                std::replace(row.begin(), row.end(), ',', ' ');
                std::istringstream fields(row);
                std::string from, to;
                ulint at;
                Check q;
                if (!(fields >> at >> from >> to >> q.kmh) || !(q.kmh > 0))
                {
                    return false;
                }
                using amu::converter::formatId;
                q.section = _simulator->roadMap()->section(
                    formatId(from, NUM_FIGURE_FOR_INTERSECTION),
                    formatId(to, NUM_FIGURE_FOR_INTERSECTION), q.up);
                if (!q.section || q.section->speedLimitAt(q.up, at) != q.kmh)
                {
                    std::cerr << "Initial speed forecast mismatch: " << row << '\n';
                    return false;
                }
                if (at % clock.unit() == 0)
                {
                    live.emplace(at, q);
                }
            }
            for (const auto& item : live)
            {
                const auto at = item.first;
                const auto& q = item.second;
                // Beyond the continuous test horizon, skip idle time on
                // the empty, unsignalized network. Run each boundary step
                // normally so the scheduler updates lanes and routing costs.
                if (at > getGVManager().getMaxTime() && at > clock.time())
                {
                    clock.setTime(at - clock.unit());
                }
                if ((at > clock.time() && !_simulator->run(at)) || clock.time() != at
                    || !matches(q))
                {
                    std::cerr << "Speed or cost mismatch at " << at << " ms on "
                              << q.section->id() << " up=" << q.up << " expected "
                              << q.kmh << " km/h\n";
                    return false;
                }
            }
            return !live.empty();
        }

    private:
        bool matches(const Check& q)
        {
            if (q.section->speedLimit(q.up) != q.kmh
                || q.section->speedLimitAt(q.up, getTimeManager().time()) != q.kmh)
            {
                return false;
            }
            for (const auto* lane : q.section->lanesWithDirection(q.up))
            {
                if (lane->speedLimit() != q.kmh) return false;
            }

            // On empty Data1 approaches each downstream turn has the same
            // free-flow travel time. Read the stored rank-0 costs directly.
            const auto* junction = q.section->intersection(q.up);
            const double seconds = 3.6 * q.section->length() / q.kmh;
            bool found = false;
            for (const auto* link : getRouterManager().routingNetwork(0)->links())
            {
                if (link->intersection() != junction || link->beginNode()->section() != q.section)
                {
                    continue;
                }
                found = true;
                const double cost = link->cost(static_cast<int>(RoutingParamIndex::TIME));
                if (!std::isfinite(cost) || std::abs(cost - seconds) > 1e-6)
                {
                    std::cerr << "Link " << link->id() << " cost " << cost
                              << " s, expected " << seconds << " s\n";
                    return false;
                }
            }
            // The reverse direction can end at a terminal with no turn.
            return found || junction->numNexts() == 1;
        }
    };
}

int main(int argc, char** argv)
{
    SpeedLimitsDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    const char* queries = std::getenv("EMATES_TEST_SPEED_LIMITS");
    if (!queries || !*queries) return app.batchRun();
    std::istringstream input(queries);
    if (!app.check(input)) return 1;
    std::cout << "SPEED_LIMITS OK\n";
    return 0;
}

#include "../AppCalc.hpp"
#include "../RandomNumberGenerator.hpp"
#include "../RoadMap.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RouterManager.hpp"
#include "../RoutingLink.hpp"
#include "../RoutingNetwork.hpp"
#include "../Simulator.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#ifdef __linux__
#include <sys/resource.h>
#endif

namespace
{
    using Clock = std::chrono::steady_clock;
    using Label = RouterBase::NodeStatusBase::NodeLabel;
    using State = RouterAStarHierarchy::NodeStatusAStarHierarchy;

    long peakKiB()
    {
#ifdef __linux__
        rusage info {};
        if (getrusage(RUSAGE_SELF, &info) == 0) return info.ru_maxrss;
#endif
        return -1;
    }

    double microseconds(Clock::duration elapsed)
    {
        return std::chrono::duration<double, std::micro>(elapsed).count();
    }

    // All measurements stay in the driver. Compile this file unchanged against
    // the previous solver to compare the same queries and instrumentation.
    template <class Router>
    struct Probe : Router
    {
        bool audit = true;
        size_t reached = 0, scanned = 0;
        Clock::duration resets {};

        void _resetRouting() override
        {
            if (audit)
            {
                reached = scanned = 0;
                for (const auto& entry : this->_snodes)
                {
                    reached += entry.second->label() != Label::UNREACHED;
                    scanned += entry.second->label() == Label::SCANNED;
                }
            }
            const auto before = Clock::now();
            Router::_resetRouting();
            resets += Clock::now() - before;
            if (!audit) return;
            if (this->_startNode || !this->_goalNodes.empty())
                throw std::runtime_error("retained start or goal");
            for (const auto& entry : this->_snodes)
            {
                const auto* node = entry.second;
                if (node->label() != Label::UNREACHED || node->prevId() != "-1"
                    || node->distance() != DBL_MAX || node->estimatedDistance() != DBL_MAX
                    || node->cost() != DBL_MAX || node->estimatedCost() != DBL_MAX)
                    throw std::runtime_error("stale A* state at " + entry.first);
            }
        }

        template <class Run>
        void measure(const std::string& name, Run run, int repeats)
        {
            audit = true;
            run();
            audit = false;
            std::vector<double> resetUs, totalUs;
            for (int batch = 0; batch < 7; ++batch)
            {
                resets = Clock::duration::zero();
                const auto before = Clock::now();
                for (int j = 0; j < repeats; ++j) run();
                totalUs.push_back(microseconds(Clock::now() - before) / repeats);
                resetUs.push_back(microseconds(resets) / repeats);
            }
            std::sort(totalUs.begin(), totalUs.end());
            std::sort(resetUs.begin(), resetUs.end());
            std::cout << "ASTAR " << name << ' ' << this->_snodes.size() << ' '
                      << reached << ' ' << scanned << ' ' << resetUs[3] << ' '
                      << totalUs[3] << ' ' << peakKiB() << '\n';
        }

        void query(const std::string& name, RoutingNode* from, RoutingNode* to,
                   size_t length, int repeats)
        {
            const VehicleType type(VehicleCategory::PASSENGER, 1);
            RandomNumberGenerator rng;
            rng.reset();
            this->setInUseOn();
            this->setVehicleType(&type);
            this->setRandomNumberGenerator(&rng);
            std::vector<RoutingNode*> path, expected;
            double expectedCost = DBL_MAX;
            measure(name, [&]() {
                this->_startNode = from;
                this->_goalNodes = {to};
                this->_beginLeg(nullptr);
                const double cost = this->_search(path);
                if (audit)
                {
                    expected = path;
                    expectedCost = cost;
                    if (path.size() != length || (path.empty() != (cost == DBL_MAX))
                        || (length && (path.front() != from || path.back() != to)))
                        throw std::runtime_error("unexpected route: " + name);
                    std::cout << "PATH " << name << ' ' << std::setprecision(17) << cost;
                    for (auto* node : path) std::cout << ' ' << node->id();
                    std::cout << std::setprecision(6) << '\n';
                }
                if (path != expected || cost != expectedCost)
                    throw std::runtime_error("path or cost changed: " + name);
            }, repeats);
        }

        // 100,000 shuffled states, including a dense sweep. Exercise the real
        // first visit and priority queue, without constructing a large road map.
        void synthetic(size_t size, int repeats)
        {
            std::vector<State*> states;
            for (size_t i = 0; i < size; ++i)
            {
                auto* state = new State;
                state->setId(std::to_string(i));
                state->setLabel(Label::UNREACHED);
                state->setPrevId("-1");
                state->setLowerId("-1");
                state->setUpperId("-1");
                state->setCost(DBL_MAX);
                state->setDistance(DBL_MAX);
                state->setEstimatedCost(DBL_MAX);
                state->setEstimatedDistance(DBL_MAX);
                this->_snodes.emplace(state->id(), state);
                states.push_back(state);
            }
            std::shuffle(states.begin(), states.end(), std::mt19937(823));
            for (int percent : {1, 10, 100})
            {
                const auto count = size * percent / 100;
                measure("states-" + std::to_string(percent), [&]() {
                    typename Router::PriorityQueue queue;
                    for (size_t i = 0; i < count; ++i)
                        this->_visitNode(states[i], nullptr, "prev", 1, 2, i, i, queue);
                    _resetRouting();
                }, repeats);
                if (reached != count) throw std::runtime_error("missing first visit");
            }
        }
    };

    template <class Router>
    void check(const std::string& name, RoutingNetwork* network, RoutingNode* from,
               RoutingNode* to, size_t length, int repeats)
    {
        Probe<Router> probe;
        probe.initialize(network);
        probe.query(name + "-same", from, from, 1, repeats);
        probe.query(name + "-trip", from, to, length, repeats);
        probe.query(name + "-fail", to, from, 0, repeats);
        probe.query(name + "-again", from, to, length, repeats);
    }

    class ResetDriver : public AppCalc
    {
    public:
        void runQueries(bool large, int repeats)
        {
            auto* network = getRouterManager().routingNetwork();
            auto node = [&](const char* a, const char* b) {
                bool up;
                auto* road = _simulator->roadMap()->section(a, b, up);
                if (!road) throw std::runtime_error("missing query section");
                return network->convertS2N(road, up);
            };
            auto* from = large ? node("000000", "000001") : node("000001", "000000");
            auto* to = large ? node("000003", "000004") : node("000000", "000002");
            if (!from || !to) throw std::runtime_error("missing query node");
            check<RouterAStar>("base", network, from, to, large ? 4 : 2, repeats);
            check<RouterAStarHierarchy>("hierarchy", network, from, to, large ? 4 : 2, repeats);
            if (!large) return;

            // Isolate Data3's straight 0→1→2→3→4 corridor. Every state of
            // this directed graph must be expanded, including both endpoints.
            RoutingNetwork corridor;
            corridor.setNetworkRank(0);
            RoutingNode* first = nullptr;
            RoutingNode* previous = nullptr;
            for (int i = 0; i < 4; ++i)
            {
                const auto a = "00000" + std::to_string(i);
                const auto b = "00000" + std::to_string(i + 1);
                bool up;
                auto* section = _simulator->roadMap()->section(a, b, up);
                auto* current = new RoutingNode(section, up);
                current->setLowestNode(current);
                corridor.addNode(current);
                if (previous)
                {
                    auto* link = new RoutingLink(
                        _simulator->roadMap()->intersection(a), previous, current);
                    link->setRank(0);
                    link->setLinkType(RoutingLink::RoutingLinkType::FLAT);
                    previous->addOutLink(link);
                    current->addInLink(link);
                    corridor.addLink(link);
                }
                else first = current;
                previous = current;
            }
            for (const auto& item : corridor.nodes()) item.second->setProperty();
            for (auto* link : corridor.links())
            {
                link->setProperty();
                link->setInitialCosts();
            }
            Probe<RouterAStarHierarchy> probe;
            probe.initialize(&corridor);
            probe.query("corridor-full", first, previous, 4, repeats);
            if (probe.scanned != corridor.nodes().size())
                throw std::runtime_error("corridor did not cover every state");
        }
    };
}

int main(int argc, char** argv)
{
    const bool bench = std::getenv("EMATES_RESET_BENCHMARK") != nullptr;
    if (argc == 2 && std::string(argv[1]) == "--states")
    {
        Probe<RouterAStarHierarchy> probe;
        probe.synthetic(bench ? 100000 : 200, bench ? 6 : 1);
        return 0;
    }
    ResetDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    app.runQueries(std::getenv("EMATES_RESET_DATA3") != nullptr, bench ? 1000 : 1);
    return 0;
}

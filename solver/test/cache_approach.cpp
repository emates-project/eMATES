#include "../AppMates.hpp"
#include "../GVInitializer.hpp"
#include "../Intersection.hpp"
#include "../RandomSeedManager.hpp"
#include "../RouteCacheManager.hpp"
#include "../RouteKeyHierarchy.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RouterDijkstra.hpp"
#include <climits>
#include <iostream>
#include <sstream>

namespace
{
    template <class Router>
    struct Probe : Router
    {
        using Router::_loadCache;
    };

    std::string contents(const RouteCacheContainer& cache)
    {
        std::ostringstream out;
        cache.print(out);
        return out.str();
    }

    template <class Router, class Key>
    bool check(const char* name, const Key& key, const Intersection* via)
    {
        Probe<Router> router;
        router.setInUseOn();
        router.setVehicleType(&key.vehicleType());
        const auto* start = key.start();
        const auto* goal = key.goal();
        RouteCacheContainer cache;
        auto insert = [&](std::vector<const Intersection*> path, int count,
                          bool valid) {
            Route route;
            route.addIntersections(path, 23.0);
            route.setIsValid(valid);
            cache.addRouteCacheDirectly(new Key(key), route, count);
        };
        Route result;
        result.addIntersection(key.before(), 42.0);
        auto lookup = [&]() {
            return router._loadCache(&cache, key.before(), start, goal, {via}, result);
        };

        // The wrong approach alone would trigger count rescaling if included
        // together with a valid path, regardless of which entry wins the draw.
        insert({start, goal}, INT_MAX / 2, true);
        insert({goal}, 1, true);
        insert({via, goal}, 1, true);
        insert({start, via, start}, 1, true);
        insert({start, via, goal}, 1, false);
        insert({start, via, goal}, 0, true);
        const auto rejected = contents(cache);
        const bool miss = !lookup();
        AppMates::getRouteCacheManager().renewContainers();
        if (!miss || contents(cache) != rejected || result.cost() != 42.0
            || result.intersections().size() != 1 || result.intersection(0) != key.before())
        {
            std::cerr << name << ": changed state on miss\n";
            return false;
        }

        insert({start, via, goal}, 4, true);
        const bool hit = lookup();
        AppMates::getRouteCacheManager().renewContainers();
        const std::vector<const Intersection*> expected = {start, via, goal};
        if (!hit || result.intersections() != expected || result.cost() != 23.0
            || contents(cache).find(rejected + "5,") != 0)
        {
            std::cerr << name << ": expected only the eligible count to change\n";
            return false;
        }
        return true;
    }
}

int main()
{
    AppMates app(3600000);
    app.getGVManager().setNewFlag("FLAG_VERBOSE", false);
    GVInitializer::initialize("./", 1);
    app.getRandomSeedManager().setGlobalSeed(1);
    Intersection a("000001", "11", nullptr), b("000002", "11", nullptr),
        c("000003", "11", nullptr), d("000004", "11", nullptr);
    for (auto* intersection : {&a, &b, &c, &d})
    {
        intersection->setRDTable(nullptr);
    }
    const VehicleType type(VehicleCategory::PASSENGER, 1);
    const double weights[VEHICLE_ROUTING_PARAMETER_SIZE] = {1.0};
    const RouteKeyBase base(type, weights, &a, &b, &c);
    const RouteKeyHierarchy hierarchy(type, 1, weights, &a, &b, &c);
    bool ok = check<RouterAStarHierarchy>("hierarchical A*", hierarchy, &d);
    ok &= check<RouterAStar>("A*", base, &d);
    ok &= check<RouterDijkstra>("Dijkstra", base, &d);
    return ok ? 0 : 1;
}

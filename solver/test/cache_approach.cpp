#include "../AppMates.hpp"
#include "../GVInitializer.hpp"
#include "../GVManager.hpp"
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

    // Count owned keys so a leak fails the ordinary CTest even without LSan.
    struct TrackedKey : RouteKeyBase
    {
        explicit TrackedKey(const RouteKeyBase& key, int* released = nullptr)
            : RouteKeyBase(key), released(released) {}
        ~TrackedKey() override
        {
            if (released) ++*released;
        }
        int* released;
    };

    bool checkLifetime(const RouteKeyBase& base, const Intersection* via)
    {
        double timeWeights[VEHICLE_ROUTING_PARAMETER_SIZE] = {0.0, 1.0};
        const RouteKeyBase timeKey(
            base.vehicleType(), timeWeights, base.before(), base.start(), base.goal());
        TrackedKey fixed(base), dynamic(timeKey);
        Route route;
        route.addIntersections({base.start(), via, base.goal()}, 23.0);
        route.setIsValid(true);
        auto& manager = AppMates::getRouteCacheManager();
        auto& gv = AppMates::getGVManager();
        const char* capacity = "VEHICLE_CACHE_ROUTING_SIZE";
        const double previous = gv.getNumeric(capacity);
        int dynamicReleased = 0, staticReleased = 0;
        bool ok = true;
        {
            RouteCacheContainer cache;
            auto hit = [&](TrackedKey& key) {
                Route result;
                return cache.searchRouteCache("car", &key, {via}, result);
            };
            auto insert = [&]() {
                cache.addRouteCacheDirectly(
                    new TrackedKey(dynamic, &dynamicReleased), route, 1);
            };

            cache.addRouteCacheDirectly(new TrackedKey(fixed, &staticReleased), route, 1);
            const auto original = contents(cache);
            for (int i = 1; i <= 100; ++i)
            {
                insert();
                ok &= hit(dynamic); // Leave a reorder pending during expiry.
                cache.removeDynamicComponent();
                cache.removeDynamicComponent();
                manager.renewContainers();
                ok &= dynamicReleased == i && staticReleased == 0;
                ok &= contents(cache) == original && !hit(dynamic);
            }

            // Newly queued time-dependent entries must not resurface either.
            cache.addRouteCache("ev", new TrackedKey(dynamic, &dynamicReleased), route);
            cache.removeDynamicComponent();
            manager.renewContainers();
            ok &= dynamicReleased == 101 && !hit(dynamic) && hit(fixed);

            // A direct insertion can evict a pending hit before the next renewal.
            gv.resetNumeric(capacity, 1);
            insert();
            ok &= staticReleased == 1;
            manager.renewContainers();
            ok &= !hit(fixed) && hit(dynamic);
            cache.addRouteCache("car", new TrackedKey(fixed, &staticReleased), route);
            manager.renewContainers();
            ok &= dynamicReleased == 102 && !hit(dynamic) && hit(fixed);
            manager.renewContainers();

            gv.resetNumeric(capacity, 0);
            insert();
            ok &= staticReleased == 2 && dynamicReleased == 103;
            ok &= contents(cache).empty();

            // Mixed pending hits: expiry must retain the static hit's new
            // position, evicting the unused route when the next item arrives.
            gv.resetNumeric(capacity, 3);
            double otherWeights[VEHICLE_ROUTING_PARAMETER_SIZE] = {2.0};
            TrackedKey other(RouteKeyBase(
                base.vehicleType(), otherWeights, base.before(), base.start(), base.goal()));
            cache.addRouteCacheDirectly(new TrackedKey(fixed, &staticReleased), route, 1);
            cache.addRouteCacheDirectly(new TrackedKey(other, &staticReleased), route, 1);
            insert();
            ok &= hit(fixed);
            Route result;
            ok &= cache.searchRouteCache("truck", &dynamic, {via}, result);
            cache.removeDynamicComponent();
            manager.renewContainers();
            gv.resetNumeric(capacity, 2);
            insert();
            ok &= hit(fixed) && !hit(other);
            manager.renewContainers();
        }
        ok &= staticReleased == 4 && dynamicReleased == 105;
        gv.resetNumeric(capacity, previous);
        if (!ok) std::cerr << "Cache ownership or expiry mismatch\n";
        return ok;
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
    ok &= checkLifetime(base, &d);
    return ok ? 0 : 1;
}

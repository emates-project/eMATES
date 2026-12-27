#include "../AppMates.hpp"
#include "../GVInitializer.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../RandomSeedManager.hpp"
#include "../RouteCacheManager.hpp"
#include "../RouteKeyHierarchy.hpp"
#include "../RouterAStarHierarchy.hpp"
#include "../RouterDijkstra.hpp"
#include <atomic>
#include <climits>
#include <iostream>
#include <sstream>
#include <thread>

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

    std::string line(const RouteKeyHierarchy& key, const Route& route, int count)
    {
        RouteCache entry;
        entry.makeCache(new RouteKeyHierarchy(key), route);
        entry.setCount(count);
        std::ostringstream out;
        entry.print(out);
        return out.str();
    }

    bool checkRegistrations(
        const RouteKeyHierarchy& first, const RouteKeyHierarchy& second,
        const Intersection* via)
    {
        auto& manager = AppMates::getRouteCacheManager();
        Route direct, detour;
        direct.addIntersections({first.start(), first.goal()}, 12.0);
        detour.addIntersections({first.start(), via, first.goal()}, 23.0);
        direct.setIsValid(true);
        detour.setIsValid(true);

        // Both ranks must be available even when the same vehicle submitted both.
        for (const char* id : {"evA", "evB"})
        {
            RouteCacheContainer cache;
            cache.addRouteCache("evA", new RouteKeyHierarchy(second), detour);
            cache.addRouteCache(id, new RouteKeyHierarchy(first), detour);
            manager.renewContainers();
            RouteKeyHierarchy k1(first), k2(second);
            Route a, b;
            const bool h1 = cache.searchRouteCache("car", &k1, {via}, a);
            const bool h2 = cache.searchRouteCache("car", &k2, {via}, b);
            manager.renewContainers();
            if (!h1 || !h2 || a != detour || b != detour
                || contents(cache) != line(first, detour, 2) + line(second, detour, 2))
            {
                std::cerr << "Rank registration/reorder failed for evA and " << id
                          << ", hits " << h1 << "," << h2 << "\n";
                return false;
            }
        }

        // Interleave registrations in the reverse of vehicle order. The first
        // matching (vehicle ID, registration) fixes the position in the draw.
        RouteCacheContainer cache;
        cache.addRouteCache("evB", new RouteKeyHierarchy(second), detour);
        cache.addRouteCache("evB", new RouteKeyHierarchy(first), detour);
        cache.addRouteCache("evA", new RouteKeyHierarchy(first), direct);
        cache.addRouteCache("evA", new RouteKeyHierarchy(first), detour);
        cache.addRouteCache("evA", new RouteKeyHierarchy(first), direct);
        manager.renewContainers();
        cache.addRouteCache("evC", new RouteKeyHierarchy(first), direct);
        manager.renewContainers();
        if (contents(cache) != line(first, direct, 3) + line(first, detour, 2)
                               + line(second, detour, 1))
        {
            std::cerr << "Unexpected candidate order or duplicate counts\n";
            return false;
        }

        // Each hit counts, but one route must be moved only once. Restrict
        // approaches to force a specific hit without depending on the RNG.
        RouteKeyHierarchy key(first);
        auto hit = [&](const char* id, const Intersection* approach, const Route& route) {
            Route result;
            return cache.searchRouteCache(id, &key, {approach}, result)
                && result == route;
        };
        bool ok = hit("evB", via, detour);
        ok &= hit("evA", via, detour);
        ok &= hit("evA", first.start(), direct);
        ok &= hit("evA", via, detour);
        manager.renewContainers();
        if (!ok || contents(cache) != line(second, detour, 1) + line(first, detour, 5)
                                       + line(first, direct, 4))
        {
            std::cerr << "Repeated hits changed cache order or usage\n";
            return false;
        }
        return true;
    }

    bool checkConcurrent(
        const RouteKeyHierarchy& key, const Intersection* via,
        int threads, int draws, bool multiple)
    {
        auto& manager = AppMates::getRouteCacheManager();
        Route direct, detour;
        direct.addIntersections({key.start(), key.goal()}, 12.0);
        detour.addIntersections({key.start(), via, key.goal()}, 23.0);
        direct.setIsValid(true);
        detour.setIsValid(true);

        RouteCacheContainer cache;
        // Two equal counts just over the combined limit force one rescale.
        const int initial = multiple ? INT_MAX / 4 + 1 : 1;
        cache.addRouteCacheDirectly(new RouteKeyHierarchy(key), direct, initial);
        if (multiple)
        {
            cache.addRouteCacheDirectly(new RouteKeyHierarchy(key), detour, initial);
        }

        std::atomic<int> ready {0};
        std::vector<std::thread> workers;
        std::vector<int> directHits(threads), detourHits(threads);
        std::vector<RouteCacheContainer> local(threads);
        for (int id = 0; id < threads; ++id)
        {
            workers.emplace_back([&, id]() {
                RouteKeyHierarchy lookup(key);
                const auto user = std::to_string(id);
                Route result;
                ++ready;
                while (ready.load() < threads) std::this_thread::yield();
                // Independent containers also share the manager's renewal list.
                if (multiple)
                {
                    local[id].addRouteCache(user, new RouteKeyHierarchy(key), direct);
                }
                for (int i = 0; i < draws; ++i)
                {
                    if (!cache.searchRouteCache(user, &lookup, {key.start(), via}, result))
                    {
                        return;
                    }
                    if (result == direct) ++directHits[id];
                    else if (result == detour) ++detourHits[id];
                    // Exercise the duplicate-registration increment during draws.
                    if (multiple)
                    {
                        cache.addRouteCache(user, new RouteKeyHierarchy(key), direct);
                    }
                }
            });
        }
        for (auto& worker : workers) worker.join();
        manager.renewContainers();
        int a = 0, b = 0;
        for (int id = 0; id < threads; ++id)
        {
            if (multiple && contents(local[id]) != line(key, direct, 1))
            {
                std::cerr << "Lost a container from the renewal list\n";
                return false;
            }
            a += directHits[id];
            b += detourHits[id];
        }
        const int calls = threads * draws;
        const auto directLine = line(key, direct, a + (multiple ? initial / 2 + calls : 1));
        const auto detourLine = multiple ? line(key, detour, b + initial / 2) : "";
        const auto saved = contents(cache);
        if (a + b != calls || (saved != directLine + detourLine
                               && saved != detourLine + directLine))
        {
            std::cerr << "Lost cache hits with " << threads << " worker(s), "
                      << draws << " draw(s) each, multiple=" << multiple << "\n";
            return false;
        }
        return true;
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
    const RouteKeyHierarchy rank2(type, 2, weights, &a, &b, &c);
    ok &= checkRegistrations(hierarchy, rank2, &d);
    ok &= checkConcurrent(hierarchy, &d, 2, 1, false); // One entry, two hits, count 3.
    for (int threads : {1, 2, 4, 8})
    {
        ok &= checkConcurrent(hierarchy, &d, threads, 64, false);
        ok &= checkConcurrent(hierarchy, &d, threads, 64, true);
    }
    return ok ? 0 : 1;
}

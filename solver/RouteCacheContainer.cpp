/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RouteCacheContainer.cpp
 */
#include "RouteCacheContainer.hpp"
#include "AppMates.hpp"
#include "RouteCache.hpp"
#include "RouteCacheManager.hpp"
#include "RouteKeyBase.hpp"
#include "Intersection.hpp"
#include "Section.hpp"
#include "GVManager.hpp"
#include <algorithm>
#include <iostream>
#include <fstream>
#include <cassert>
#include <cstdlib>
#include <climits>
#include <iterator>
#include <utility>

using namespace std;

namespace
{
    // 保存時と規制が違えば，禁止された途中の転向や単路を再利用しない．
    // Strict runs must also reject stale turns and sections inside the path.
    bool permitsPath(const RouteKeyBase& key, const vector<const Intersection*>& path)
    {
        const auto* from = key.before();
        for (size_t i = 1; i < path.size(); ++i)
        {
            const auto* via = path[i - 1];
            const auto* section = via->nextSection(path[i]);
            if (!section || (from && !via->hasValidPath(from, path[i]))
                || section->entryRestriction(from, via, key.vehicleType()))
            {
                return false;
            }
            from = via;
        }
        return true;
    }
}

//======================================================================
RouteCacheContainer::RouteCacheContainer()
{
    _intersection = nullptr;
    _rng.reset();
    _isUsed = false;
#ifdef _OPENMP
    omp_init_lock(&_lock);
#endif //_OPENMP
}

//======================================================================
RouteCacheContainer::RouteCacheContainer(Intersection* inter)
    : RouteCacheContainer()
{
    _intersection = inter;
}

//======================================================================
RouteCacheContainer::~RouteCacheContainer()
{
#ifdef _OPENMP
    omp_destroy_lock(&_lock);
#endif //_OPENMP
}

//======================================================================
void RouteCacheContainer::addRouteCacheDirectly(
    const RouteKeyBase* key, const Route& route, int count)
{
    unique_ptr<const RouteKeyBase> ownedKey(key);
    CachePtr component(new RouteCache());
    component->makeCache(ownedKey.release(), route);
    component->setCount(count);
    _components.push_back(std::move(component));
    _trimToCapacity();
}

//======================================================================
void RouteCacheContainer::addRouteCache(
    const std::string& userId, const RouteKeyBase* key, const Route& route)
{
    unique_ptr<const RouteKeyBase> ownedKey(key);
    // 同じ内容が既に格納されていないかチェックする．
    // Check if the same cache is already stored.
    for (const auto& itr : _components)
    {
        if (itr->equals(const_cast<RouteKeyBase*>(key), route) && itr->count() > 0)
        {
            // 見つかった場合，使用回数をカウントアップする．
            // If found, count up the number of uses.
            itr->countUp();
            return;
        }
    }

    // 見つからなかった場合，新たに登録する
    // If not found, register new cache.
    CachePtr component(new RouteCache());
    component->makeCache(ownedKey.release(), route);
    component->setCount(1);

#ifdef _OPENMP
    omp_set_lock(&_lock);
#endif //_OPENMP

    // 同一キーかつ同一経路だけを統合し，最小IDの最初の登録位置を使う．
    // Merge only identical key/route pairs. The first registration by
    // the smallest ID determines the position, independently of lock order.
    for (auto it = _componentsAdded.begin(); it != _componentsAdded.end(); ++it)
    {
        if (!it->second->equals(const_cast<RouteKeyBase*>(key), route))
        {
            continue;
        }
        if (userId < it->first)
        {
            component->setCount(it->second->count() + 1);
            _componentsAdded.erase(it);
        }
        else
        {
            it->second->countUp();
            component.reset();
        }
        break;
    }
    if (component)
    {
        _componentsAdded.emplace(userId, std::move(component));
    }
    if (!_isUsed)
    {
        _isUsed = true;
        AppMates::getRouteCacheManager().addUsedContainer(this);
    }

#ifdef _OPENMP
    omp_unset_lock(&_lock);
#endif //_OPENMP
}

//======================================================================
bool RouteCacheContainer::searchRouteCache(
    const std::string& userId, RouteKeyBase* key,
    const vector<const Intersection*>& approaches, Route& result_route)
{
    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // コピーする候補を収集する．
    // Collect candidates to copy.
    vector<RouteCache*> candidates;
    vector<int>         candCounts;
    long long           sumCounts = 0;
    const bool strict = AppMates::getGVManager().getFlag("FLAG_STRICT_ROUTING");

    for (const auto& itr : _components)
    {
        if (!itr->hasEqualKey(key))
        {
            continue;
        }
        const int count = itr->count();
        if (count <= 0)
        {
            continue;
        }
        // 回数補正・抽選・並べ替えの前に今回の進入条件を適用する．
        // Filter before scaling counts, drawing or reordering any entries.
        const auto& route = itr->route();
        const auto& path = route.intersections();
        if (!route.isValid() || path.size() < 2 || path.front() != key->start()
            || path.back() != key->goal()
            || find(approaches.begin(), approaches.end(), path[path.size() - 2])
                   == approaches.end()
            || (strict && !permitsPath(*key, path)))
        {
            continue;
        }
        candidates.push_back(itr.get());
        candCounts.push_back(count);
        sumCounts += count;
    }
    if (candidates.empty())
    {
        // 条件を満たす候補が見つからなかった
        // No candidates that meet the criteria
        return false;
    }

    while (sumCounts > INT_MAX / 2)
    {
        sumCounts = 0;
        /*
         * シミュレーションを繰り返すとcountがあふれるため補正する．
         *
         * Correct count because it will overflow when simulation is
         * repeated.
         */
        for (unsigned int i = 0; i < candidates.size(); i++)
        {
            candidates[i]->divideCountBy(2);
            candCounts[i] = candidates[i]->count();
            sumCounts += candCounts[i];
        }
    }

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // コピーするキャッシュを決定する．
    // Decide which cache to copy.
    int rnd   = _rng.uniform(static_cast<int>(sumCounts));
    int index = 0;
    while (true)
    {
        if (rnd < candCounts[index])
        {
            break;
        }
        else
        {
            rnd -= candCounts[index];
            index++;
        }
    }
    candidates[index]->countUp();

    // 経路のコピー
    // Copy route
    const Route& route = candidates[index]->route();
    result_route.clearIntersections();
    result_route = route;

#ifdef _OPENMP
    omp_set_lock(&_lock);
#endif //_OPENMP

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    // 選択されたキャッシュを次ステップのrenewRouteCacheで更新する
    // Update selected caches with renewRouteCache in the next step

    // 同じ経路への複数のヒットも最小IDの初回の位置で一度だけ移動する．
    // Move a repeated hit just once, at its first position for the smallest ID.
    auto queued = _componentsReordered.begin();
    for (; queued != _componentsReordered.end(); ++queued)
    {
        if (queued->second == candidates[index])
        {
            break;
        }
    }
    if (queued == _componentsReordered.end() || userId < queued->first)
    {
        if (queued != _componentsReordered.end())
        {
            _componentsReordered.erase(queued);
        }
        _componentsReordered.emplace(userId, candidates[index]);
    }

    // このRouteCacheContainerを次ステップの更新対象にする
    // Make this RouteCacheContainer the update target of the next step
    if (!_isUsed)
    {
        _isUsed = true;
        AppMates::getRouteCacheManager().addUsedContainer(this);
    }

#ifdef _OPENMP
    omp_unset_lock(&_lock);
#endif //_OPENMP

    return true;
}

//======================================================================
void RouteCacheContainer::renewRouteCache()
{
    // componentsReordered，_componentsAddedの順で処理する
    // Process _componentsReordered and _componentsAdded in order.

    // 利用者ID順に所有権を末尾へ移し、それ以外の順序を維持する。
    // Move hits to the back in user ID order, preserving the other entries.
    if (!_componentsReordered.empty())
    {
        for (const auto& request : _componentsReordered)
        {
            const auto pos = find_if(
                _components.begin(), _components.end(),
                [&](const CachePtr& entry) {
                    return entry.get() == request.second;
                });
            assert(pos != _components.end());
            CachePtr hit = std::move(*pos);
            _components.push_back(std::move(hit));
        }
        _componentsReordered.clear();
        _components.erase(
            remove(_components.begin(), _components.end(), nullptr), _components.end());
    }

    for (auto& item : _componentsAdded)
    {
        _components.push_back(std::move(item.second));
    }
    _componentsAdded.clear();
    _trimToCapacity();
    _isUsed = false;
}

//======================================================================
void RouteCacheContainer::_trimToCapacity()
{
    const auto capacity = static_cast<unsigned int>(
        AppMates::getGVManager().getNumeric("VEHICLE_CACHE_ROUTING_SIZE"));
    while (_components.size() > capacity)
    {
        // 直接追加により並べ替え前に追い出される場合もある。
        // A direct insertion may evict an entry before its queued reorder.
        for (auto it = _componentsReordered.begin();
             it != _componentsReordered.end(); ++it)
        {
            if (it->second == _components.front().get())
            {
                _componentsReordered.erase(it);
                break;
            }
        }
        _components.pop_front();
    }
}

//======================================================================
void RouteCacheContainer::removeDynamicComponent()
{
    // 所有者より先に並べ替え待ちの参照を除き、追加待ちからの復活も防ぐ。
    // Drop borrowed references first and prevent pending additions from
    // reintroducing expired routes on the next renewal.
    for (auto it = _componentsReordered.begin(); it != _componentsReordered.end();)
    {
        it = it->second->isStatic() ? next(it) : _componentsReordered.erase(it);
    }
    for (auto it = _componentsAdded.begin(); it != _componentsAdded.end();)
    {
        it = it->second->isStatic() ? next(it) : _componentsAdded.erase(it);
    }
    auto itr = remove_if(
        _components.begin(), _components.end(),
        [](const CachePtr& entry) { return !entry->isStatic(); });
    _components.erase(itr, _components.end());
}

//======================================================================
void RouteCacheContainer::print(ostream& out) const
{
    for (const auto& itr : _components)
    {
        itr->print(out);
    }
}

//======================================================================
void RouteCacheContainer::printStatic(ostream& out) const
{
    for (const auto& itr : _components)
    {
        if (itr->isStatic())
        {
            itr->print(out);
        }
    }
}

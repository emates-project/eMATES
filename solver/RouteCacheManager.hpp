/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RouteCacheManager.hpp
 */
#ifndef __ROUTE_CACHE_MANAGER_HPP__
#define __ROUTE_CACHE_MANAGER_HPP__
#include "Intersection.hpp"
#include "ManagerBase.hpp"
#include "RoadMap.hpp"
#include "RouteCacheContainer.hpp"
#include <mutex>
#include <vector>
#include <typeinfo>

//######################################################################
/**
 * @~japanese
 * 大域的経路探索を管理する
 *
 * 経路探索用ネットワーク(RoutingMap)と経路探索器(Router)を持つ
 *
 * @~english
 * Manage global routing
 *
 * Retain map for route search (RoutingMap) and route searcher
 * (pathfinder : PF)
 * 
 * @~ @ingroup Manager Routing
 */
class RouteCacheManager : public ManagerBase
{
    friend class ManagerPool;

private:
    RouteCacheManager()
    {
        _usedContainers.clear();
        _className = typeid(this).name();
    }
    ~RouteCacheManager() {}

    /**
     * @~japanese 親クラスの関数のオーバーライド
     * @~english  Override functions of parent class
     */
    void _finalizeInside() override {};

    //==================================================================
    /**
     * @~japanese @name 経路探索結果の保存に関する操作
     * @~english  @name Operations for storing route search results
     */
    ///@{
public:
    /**
     * @~japanese
     * 使用された経路探索結果コンテナ @p container を追加する
     *
     * @~english
     * Add used route search result container @p container.
     */
    void addUsedContainer(RouteCacheContainer* container)
    {
        std::lock_guard<std::mutex> lock(_usedMutex);
        _usedContainers.emplace_back(container);
    }

    /**
     * @~japanese 経路探索結果コンテナを更新する
     * @~english  Update route search result containers
     */
    void renewContainers()
    {
#ifdef INCLUDE_VEHICLES
        // 登録時と逆の順序でロックを取得しないよう，一覧だけを取り出す．
        // Release the list lock before locking a container, as registration
        // takes the container lock first.
        std::vector<RouteCacheContainer*> pending;
        {
            std::lock_guard<std::mutex> lock(_usedMutex);
            pending.swap(_usedContainers);
        }
        for (auto itr : pending)
        {
            itr->renewRouteCache();
        }
#endif //INCLUDE_VEHICLES
    }

    /**
     * @~japanese すべての経路探索結果コンテナを削除する
     * @~english  Delete all route search result containers
     */
    void deleteAllContainers()
    {
        for (auto itr : _roadMap->intersections())
        {
            itr.second->deleteRouteCacheContainer();
        }
    }

    ///@}

    //==================================================================
private:
    /**
     * @~japanese 道路地図
     * @~english  Road map
     */
    RoadMap* _roadMap;

    /**
     * @~japanese
     * 更新のあった経路探索結果コンテナ
     *
     * renewContainers() の開始時に一覧を取り出し，登録済みの
     * コンテナにだけ renewRouteCache() を実行する．
     *
     * @~english
     * Updated route search result container
     *
     * Drain the list at the start of renewContainers() and call
     * renewRouteCache() only on the containers in that batch.
     */
    std::vector<RouteCacheContainer*> _usedContainers;
    std::mutex _usedMutex;

    //==================================================================
    /**
     * @~japanese @name アクセッサ
     * @~english  @name Accessor
     */
    ///@{
public:
    void setRoadMap(RoadMap* roadMap)
    {
        _roadMap = roadMap;
    }

    ///@}
};

#endif //__ROUTE_CACHE_MANAGER_HPP__

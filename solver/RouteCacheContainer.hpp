/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RouteCacheContainer.hpp
 */
#ifndef __ROUTE_CACHE_CONTAINER_HPP__
#define __ROUTE_CACHE_CONTAINER_HPP__
#include "RandomNumberGenerator.hpp"
#include "Route.hpp"
#include "RouteCache.hpp"
#include "RouteKeyBase.hpp"
#include <deque>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <vector>
#ifdef _OPENMP
#include <omp.h>
#endif //_OPENMP

class Intersection;

//######################################################################
/**
 * @~japanese 経路のキャッシュを格納するコンテナ
 *
 * 計算時間の削減のため，過去の経路探索結果をキャッシュし，同条件の探索
 * クエリに対しキャッシュした内容を返す．キャッシュファイルをインポート
 * することで過去のランにおける経路探索結果も反映できる．各交差点が所有
 * する．
 *
 * @~english  Container that stores route caches
 *
 * In order to reduce computational time, cache past routing results
 * and return the cached contents for queries with the same conditions.
 * By importing a cache file, the routing results of the past runs can
 * be reflected. Owned by each intersection.
 *
 * @~ @ingroup Routing
 */
class RouteCacheContainer
{
public:
    RouteCacheContainer();
    explicit RouteCacheContainer(Intersection* inter);
    ~RouteCacheContainer();

    /**
     * @~japanese
     * @p key，@p routeからなる1つのキャッシュを格納する
     *
     * @note
     * @p key の所有権を受け取る。
     * キャッシュファイルのインポート時のように処理順が確定している
     * 場合に用いる．
     *
     * @~english
     * Store one cache consisting of @p key, @p route
     *
     * @note
     * Takes ownership of @p key.
     * Used when the processing order is fixed, such as when importing
     * a cache file.
     */
    void addRouteCacheDirectly(
        const RouteKeyBase* key, const Route& route, int count);

    /**
     * @~japanese
     * @p key, @p route からなる1つのキャッシュをあらたに格納する
     *
     * @note
     * 既存の経路と重複する場合も @p key の所有権を受け取る。
     * マルチスレッドで動作する．処理順を固定するため，@p userId を
     * キーとして_componentsAddedに登録し，あとでまとめて更新する．
     * 
     * @~english
     * Store a new cache consisting of @p key, @p route
     *
     * @note
     * Takes ownership of @p key even when the route already exists.
     * Work in multithread. So as to fix the processing order, register
     * to _componentsAdded using @p userId as a key, and update them
     * together later.
     */
    void addRouteCache(
        const std::string& userId, const RouteKeyBase* key, const Route& route);

    /**
     * @~japanese @p key と許容進入元 @p approaches に合う経路を抽選する．
     * @~english  Sample routes matching @p key and allowed origins @p approaches.
     */
    bool searchRouteCache(
        const std::string& userId, RouteKeyBase* key,
        const std::vector<const Intersection*>& approaches, Route& result_route);

    /**
     * @~japanese キャッシュを更新する
     *
     * 前のステップで_componentsAddedおよび_componentsReorderedに
     * 登録されたキャッシュを_componentsに移す．
     *
     * @~english  Update caches
     *
     * Move the cache registered in _componentsAdded and
     * _componentsReordered in the previous step to _components.
     */
    void renewRouteCache();

    /**
     * @~japanese 動的なキャッシュを消去する
     *
     * 道路ネットワークのコスト更新時に呼び出される．
     *
     * @~english  Remove dynamic caches
     *
     * Called when the road network cost is updated.
     */
    void removeDynamicComponent();

    /**
     * @~japanese 格納しているキャッシュを@p out に出力する
     * @~english  Output stored caches to @p out
     */
    void print(std::ostream& out) const;

    /**
     * @~japanese
     * 格納しているキャッシュのうち静的なキャッシュを@p out に出力する
     *
     * @~english
     * Output static caches out of stored caches to @p out
     */
    void printStatic(std::ostream& out) const;

    //==================================================================
private:
    /**
     * @~japanese このコンテナを所有する交差点
     * @~english  Intersection that owns this container
     */
    Intersection* _intersection;

    /**
     * @~japanese 経路のキャッシュ
     *
     * @note
     * 各要素を一意に所有し、失効・追い出し時に解放する。
     *
     * @~english  Route caches
     *
     * Each cache has one owner and is released on expiry or eviction.
     */
    using CachePtr = std::unique_ptr<RouteCache>;
    std::deque<CachePtr> _components;

    /**
     * @~japanese
     * 追加・並べ替えは利用者ID順，同一ID内では登録順に処理する．
     * multimap は同一キーの挿入順を維持する．
     *
     * @~english
     * Process additions and hits by user ID. A multimap preserves
     * insertion order within each ID, including multiple CS candidates.
     */
    std::multimap<std::string, CachePtr> _componentsAdded;

    /**
     * @~japanese
     * 並べ替えを待つ _components の要素への非所有参照
     *
     * @~english
     * Non-owning references into _components, pending reordering
     */
    std::multimap<std::string, RouteCache*> _componentsReordered;

    void _trimToCapacity();

    /**
     * @~japanese 乱数生成器
     * @~english  Random number generator
     */
    RandomNumberGenerator _rng;

    /**
     * @~japanese 前ステップで使用されたかどうか
     *
     * 使用されたコンテナのみを対象にして renewRouteCache() を呼び出す
     *
     * @~english  Whether it was used in the previous step
     *
     * Call renewRouteCache() only for used containers.
     */
    bool _isUsed;

#ifdef _OPENMP
    /**
     * @~japanese ロック変数
     * @~english  Lock variable
     */
    omp_lock_t _lock;
#endif //_OPENMP

    //==================================================================
    /**
     * @~japanese @name アクセッサ
     * @~english  @name Accessor
     */
    ///@{
public:
    Intersection* intersection() const
    {
        return _intersection;
    }

    void serIntersection(Intersection* inter)
    {
        _intersection = inter;
    }

    ///@}
};

#endif //__ROUTE_CACHE_CONTAINER_HPP__

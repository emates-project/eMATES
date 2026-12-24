/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file RouterBase.cpp
 */
#include "RouterBase.hpp"
#include "AppMates.hpp"
#include "CSNodeFast.hpp" // [EV]
#include "RoadMap.hpp"
#include "RouteCacheContainer.hpp"
#include "RouteKeyBase.hpp"
#include "RoutingRecorder.hpp"
#include "Section.hpp"
#include "LinkFlowRecord.hpp"
#include "Intersection.hpp"
#include "Route.hpp"
#include "RouterManager.hpp"
#include "RoutingNetwork.hpp"
#include "RoutingNode.hpp"
#include "RoutingLink.hpp"
#include "VehicleGlobalRoute.hpp"
#include "VehicleTypeManager.hpp"
#include "GVManager.hpp"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>
#include <typeinfo>
#include <vector>
#include <cassert>

using namespace std;

//======================================================================
RouterBase::RouterBase()
{
    _startNode = nullptr;
    _goalNodes.clear();

    _resetStatus();
    _isInUse  = false;
    _recorder = nullptr;

    _id          = "0";
    _vehicleType = nullptr;
    _rng         = nullptr;
}

//======================================================================
RouterBase::~RouterBase()
{
    if (_recorder)
    {
        delete _recorder;
    }
}

//======================================================================
string RouterBase::cacheHeader(const RoadMap& roadMap) const
{
    // 経路を値付けし直すだけでは、条件変更後の安い迂回路を見落とす。
    // Repricing alone would miss a cheaper alternative after a policy change.
    ostringstream out;
    // 旧経路は集約区間内の同じ転向を1回と数えて選んでいる。
    // Routes optimized with per-link flags may no longer minimize movement costs.
    out << typeid(*this).name() << "|movements:1";
    auto stations = roadMap.csNodesFast();
    sort(stations.begin(), stations.end(),
         [](const CSNodeBase* a, const CSNodeBase* b) { return a->id() < b->id(); });
    out << setprecision(numeric_limits<double>::max_digits10);
    for (const auto* station : stations)
    {
        out << "|cs:" << station->id() << ':' << station->allowsPassage()
            << ':' << station->passageMetres() << ':' << station->passageSeconds();
    }
    return out.str();
}

//======================================================================
bool RouterBase::generateRouteCache(
    RoadMap* roadMap, vector<string>& tokens) const
{
    assert(tokens.size() > 5);

    bool         isValidLine = true;
    unsigned int index       = 0;

    // 第1カラムは使用回数
    // First column is number of use
    int count = stoi(tokens[index]);
    index++;

    // 第2カラムは車種ID
    // Second column is vehicle type
    VehicleType type(tokens[index]);
    index++;

    // 第3カラムからは経路探索パラメータ
    // Routing parameters are from the third column
    double weights[VEHICLE_ROUTING_PARAMETER_SIZE];
    for (unsigned int i = 0; i < VEHICLE_ROUTING_PARAMETER_SIZE; i++)
    {
        weights[i] = stod(tokens[index]);
        index++;
    }

    /*
     * 次のカラムは出発地に至る交差点の識別番号
     *
     * The next column is the Intersection ID number leading to the
     * start point
     */
    const Intersection* past = roadMap->intersection(tokens[index]);
    index++;

    // 次のカラムは出発交差点の識別番号
    // The next column is the start Intersection ID number
    const Intersection* start = roadMap->intersection(tokens[index]);
    index++;

    // 次のカラムは目的交差点の識別番号
    // The next column is the goal Intersection ID number
    const Intersection* goal = roadMap->intersection(tokens[index]);
    index++;

    // 以降のカラムは経路
    // Subsequent columns are route
    Route route;
    for (; index < tokens.size(); index++)
    {
        const Intersection* inter
            = roadMap->intersection(tokens[index]);
        if (!inter)
        {
            isValidLine = false;
            break;
        }
        route.addIntersection(inter);
    }

    if (!past || !start || !goal || !isValidLine)
    {
        return false;
    }

    RouteKeyBase* key
        = new RouteKeyBase(type, weights, past, start, goal);

    const_cast<Intersection*>(past)
        ->routeCacheContainer()
        ->addRouteCacheDirectly(key, route, count);

    return true;
}

//======================================================================
double RouterBase::_sectionCost(const Section* section, bool up) const
{
    // 進入単路だけを数え、交差点内の距離と転向待ちは次のリンクに任せる。
    // Stop before the junction. Its length and turn delay belong to the next link.
    const double metres = section->length();
    const double timeWeight = _weights[static_cast<int>(RoutingParamIndex::TIME)];
    double cost = metres * _weights[static_cast<int>(RoutingParamIndex::DISTANCE)];
    if (timeWeight != 0)
    {
        const auto* flow = section->linkFlowRecord(up);
        const double ms = flow ? flow->estimatedTravelTimeInSection() : 0;
        // 初回の観測までは RoutingLink::setInitialCosts と同じ換算を使う。
        // Use the same initial seconds per metre as RoutingLink::setInitialCosts.
        const double seconds = ms == 0 ? metres * 0.03 : ms / 1000.0;
        cost += timeWeight * seconds;
    }
    return cost;
}

//======================================================================
size_t RouterBase::_firstPass(const RoutingLink* link) const
{
    // 充電後の最初の実移動だけを免除。階層切替リンクには施設がない。
    // Exempt just the service departure. Rank transitions have no stations.
    return _leavingChargingStop && !link->stations().empty()
        && link->beginNode()->lowestNode() == _startNode ? 1 : 0;
}

//======================================================================
bool RouterBase::_permitsPassage(const RoutingLink* link) const
{
    const auto& stations = link->stations();
    for (size_t i = _firstPass(link); i < stations.size(); ++i)
    {
        if (!stations[i]->allowsPassage())
        {
            return false;
        }
    }
    return true;
}

//======================================================================
double RouterBase::_passageCost(const CSNodeFast* station) const
{
    // 走行距離・走行時間の重みを使う。実際の走行記録には加えない。
    // Use road weights. These preferences do not change simulated odometry or time.
    return station->passageMetres() * _weights[static_cast<int>(RoutingParamIndex::DISTANCE)]
        + station->passageSeconds() * _weights[static_cast<int>(RoutingParamIndex::TIME)];
}

//======================================================================
double RouterBase::_linkCost(const RoutingLink* link) const
{
    double cost = 0;
    for (unsigned int i = 0; i < VEHICLE_ROUTING_PARAMETER_SIZE; ++i)
    {
        if (_weights[i] != 0)
        {
            cost += _weights[i] * link->cost(i);
        }
    }
    const auto& stations = link->stations();
    for (size_t i = _firstPass(link); i < stations.size(); ++i)
    {
        cost += _passageCost(stations[i]);
    }
    return cost;
}

//======================================================================
bool RouterBase::_improvesGoal(const NodeStatusBase* candidate, double& best)
{
    const auto* node = candidate->routingNode()->lowestNode();
    if (candidate->cost() >= best || !_isNodeIdIncluded(node, _goalNodes))
    {
        return false;
    }
    // g は進入単路の上流端まで。方向ごとに終端単路を加えてから比較する。
    // g ends at the upstream edge. Compare complete costs for each approach.
    const double total = candidate->cost() + _sectionCost(node->section(), node->isUp());
    if (total < best && _canAcceptGoal(node))
    {
        best = total;
        return true;
    }
    return false;
}

//======================================================================
bool RouterBase::_cachedLegCost(const Route& route, double& cost) const
{
    // 旧キャッシュには交差点列しかない。現在の最下層リンクで再評価する。
    // File caches contain only intersections. Reprice using current physical links.
    const auto& path = route.intersections();
    const RoutingNode* node = _startNode;
    if (path.empty() || path.front() != node->section()->intersection(node->isUp()))
    {
        return false;
    }
    cost = 0;
    for (size_t i = 1; i < path.size(); ++i)
    {
        const auto* section = path[i - 1]->nextSection(path[i]);
        if (!section)
        {
            return false;
        }
        const auto* next = AppMates::getRouterManager().routingNetwork(0)
            ->convertS2N(section, section->isUp(path[i - 1], path[i]));
        const auto* link = next ? node->outLink(next) : nullptr;
        if (!link || !_permitsPassage(link))
        {
            return false;
        }
        cost += _linkCost(link);
        node = next;
    }
    cost += _sectionCost(node->section(), node->isUp());
    return isfinite(cost);
}

//======================================================================
Route RouterBase::search(
    const Intersection* from, const Intersection* next,
    const vector<const Intersection*>& gates)
{
    return _searchGates(from, next, gates, nullptr);
}

Route RouterBase::searchTrial(
    const Intersection* from, const Intersection* next,
    const vector<const Intersection*>& gates, vector<double>& costs, double travelledMetres,
    const Intersection* chargingStop, vector<unsigned int>* passes, vector<double>* passCosts)
{
    costs.clear();
    if (passes)
    {
        passes->clear();
    }
    if (passCosts)
    {
        passCosts->clear();
    }
    return _searchGates(from, next, gates, &costs, travelledMetres, chargingStop, passes, passCosts);
}

Route RouterBase::_searchGates(
    const Intersection* from, const Intersection* next,
    const vector<const Intersection*>& gates, vector<double>* trialCosts,
    double travelledMetres, const Intersection* chargingStop, vector<unsigned int>* passes,
    vector<double>* passCosts)
{
    /*
     * 最初の探索で用いる startNode は from から next への Section
     * である．Section の下流側 (next) から経路探索を開始する．
     * 厳密には startNode から出る RoutingLink から探索を開始し，
     * 最後に RoutingLink に含まれる Intersection を戻すことになる．
     * 戻される Intersection のvectorの先頭は next であり from でない
     * ので，まずは from のみ最初に route に格納しておく．
     *
     * The startNode used in the first search is Section from "from"
     * to "next". Start routing from the downstream side (next) of
     * Section. To be exact, the routing starts from the RoutingLink
     * that exits from startNode, and finally the Intersection included
     * in the RoutingLink is returned. Since the head of the returned
     * Intersection vector is "next" and not "from", only "from" is
     * first stored in "route".
     */
    Route route;
    // 最初の実単路は未走行分だけ。隣接CSでもこの費用を候補に含める。
    // Count the remaining first section even when the candidate is adjacent.
    const auto* first = from->nextSection(next);
    const double remaining = first->length() > 0
        ? 1.0 - min(1.0, max(0.0, travelledMetres / first->length())) : 0.0;
    route.addIntersection(from, remaining > 0
        ? remaining * _sectionCost(first, first->isUp(from, next)) : 0);
    const RoutingNode* previousApproach = nullptr;
    // 同一施設を再訪しても、指定した訪問だけを免除する。終点は出発しない。
    // Only the nominated visit is served. A destination has no outgoing leg.
    auto service = chargingStop && !gates.empty() && chargingStop != gates.back()
        ? find(gates.begin(), gates.end(), chargingStop) : gates.end();
    unsigned int passCount = 0;
    double passage = 0;
    auto failedRoute = [&]() {
        // 失敗時は部分経路と各ゲートまでの内訳を破棄する。
        // Do not return partial paths or gate breakdowns after a failed leg.
        route.clearIntersections();
        route.addIntersection(from);
        route.addIntersection(gates.back(), DBL_MAX);
        route.setIsValid(false);
        if (trialCosts)
        {
            trialCosts->clear();
        }
        if (passes)
        {
            passes->clear();
        }
        if (passCosts)
        {
            passCosts->clear();
        }
        _resetStatus();
        return route;
    };
    auto recordGate = [&]() {
        if (trialCosts)
        {
            trialCosts->push_back(route.cost());
        }
        if (passes)
        {
            passes->push_back(passCount);
        }
        if (passCosts)
        {
            passCosts->push_back(passage);
        }
    };

    // gatesによって複数回の探索に分割される
    // Divided int multiple searches by gates
    for (int i = 0; i < static_cast<int>(gates.size()) - 1; i++)
    {
        recordGate();
        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 探索の始点に至る交差点
        // Intersection leading to the start of the routing
        const Intersection* leadIntersection
            = _getLeadIntersection(i, from, route);

        // 探索の始点
        // Start intersection of the routing
        const Intersection* startIntersection
            = _getStartIntersection(i, next, route, gates);
        const auto* station = gates.begin() + i == service
            ? dynamic_cast<const CSNodeFast*>(startIntersection) : nullptr;
        _leavingChargingStop = station != nullptr;

        // 行き止まり型の反転は実際に充電する場合だけ。
        // The synthetic approach for a turnaround applies only to a service visit.
        if (station && station->deadend() && gates[i + 1] != station)
        {
            const auto* reverse = station->nextAnother(leadIntersection);
            if (!reverse || !station->hasValidPath(reverse, leadIntersection))
            {
                return failedRoute();
            }
            leadIntersection = reverse;
        }

        // 探索の終点
        // Goal intersection of the routing
        const Intersection* goalIntersection = gates[i + 1];

        // スタートノードの決定と経路キャッシュコンテナの取得
        // Determine start node and route cache container
        _findStartNode(leadIntersection, startIntersection);
        assert(_startNode);
        // 起点単路は計上済み。行き止まり型CSでは探索用の仮想進入分を除く。
        // Each leg overlaps its predecessor. Remove the search approach, which
        // can be virtual when a dead-end station reverses the vehicle.
        const double overlap = _sectionCost(_startNode->section(), _startNode->isUp());
        _beginLeg(previousApproach);
        // 後続の経由地に応じた進入方向の制約はキャッシュ利用時も共通．
        // The next gate constrains the approach even on a cache hit.
        _findGoalNodes(goalIntersection, gates, i);
        const auto approaches = trialCosts ? vector<const Intersection*>{}
                                           : _cacheableApproaches();
        RouteCacheContainer* routeCacheContainer
            = const_cast<Intersection*>(leadIntersection)
                  ->routeCacheContainer();

        // キャッシュの利用
        // Use cache
        const bool tryCache = !trialCosts && _rng->uniform() < AppMates::getGVManager().getNumeric(
            "VEHICLE_CACHE_ROUTING_PROBABILITY");
        if (tryCache && !approaches.empty())
        {
            Route cachedRoute;
            bool  isCacheFound = _loadCache(
                routeCacheContainer, leadIntersection,
                startIntersection, goalIntersection, approaches, cachedRoute);

            // キャッシュを利用できた場合は探索を行う必要はない
            // No need to routing if any route caches are available
            double cachedCost;
            if (isCacheFound && _cachedLegCost(cachedRoute, cachedCost))
            {
                previousApproach = nullptr;
                route.addIntersections(cachedRoute.intersections(), cachedCost - overlap);
                continue;
            }
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // 経路探索の実行
        // Process routing
        vector<RoutingNode*> results;
        double gateCost = _search(results);

        // 探索に失敗した場合
        // The case that routing failed
        if (results.empty())
        {
            cerr << "search route(from:" << gates[i]->id()
                 << ", to:" << gates[i + 1]->id() << ") failed."
                 << endl;
            for (const auto& approach : _approaches)
            {
                if (approach.accepted)
                {
                    continue;
                }
                const auto* node = approach.node;
                cerr << "  rejected approach "
                     << node->section()->intersection(!node->isUp())->id()
                     << "->" << goalIntersection->id() << " type=" << *_vehicleType
                     << (node->permitsPassing(*_vehicleType)
                             ? " (probability)" : " (restriction)") << endl;
            }
            return failedRoute();
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        // routeに結果を格納する
        // Store the routing result in "route"
        route.setIsValid(true);
        previousApproach = results.back();
        const vector<const Intersection*> intersections
            = _convertNodesToIntersections(results);
        route.addIntersections(intersections, gateCost - overlap);
        if (_leavingChargingStop && intersections.size() == 1)
        {
            ++service; // 同一地点の連続ゲート / Consecutive gates at one visit.
        }
        if (passes || passCosts)
        {
            // 末尾は到着のみ。通過は次の実移動がある交差点で数える。
            // A pass requires an outgoing movement, so exclude the terminal node.
            for (size_t j = _leavingChargingStop ? 1 : 0; j + 1 < intersections.size(); ++j)
            {
                if (const auto* station = dynamic_cast<const CSNodeFast*>(intersections[j]))
                {
                    ++passCount;
                    passage += _passageCost(station);
                }
            }
        }

        //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
        /*
         * この回の探索結果を保存する
         *   route にはこれまでの探索結果がすべて保存されているので注意
         *
         * Save this search result
         *   Note that route stores all search results so far
         */
        if (!approaches.empty() && intersections.size() >= 2)
        {
            Route subRoute;
            subRoute.addIntersections(intersections, gateCost);
            _saveCache(
                routeCacheContainer, leadIntersection, startIntersection,
                intersections.back(), subRoute);
        }
    }

    recordGate();
    // 属性を元に戻す
    // Reset internal state
    _resetStatus();
    return route;
}

//======================================================================
const Intersection* RouterBase::_getLeadIntersection(
    unsigned int n, const Intersection* inter, Route& route)
{
    if (n == 0)
    {
        return inter;
    }
    else
    {
        /*
         * route.intersections() の最後から2番目の要素は，
         * startIntersection に至る直前の Intersection
         *
         * The second element from the end of route.intersections() is
         * the intersection just before startIntersection.
         */
        return route.intersection(route.intersections().size() - 2);
    }
}

//======================================================================
const Intersection* RouterBase::_getStartIntersection(
    unsigned int n, const Intersection* inter, Route& route,
    const std::vector<const Intersection*>& gates)
{
    if (n == 0)
    {
        return inter;
    }
    else
    {
        /*
         * leadIntersection->startIntersection の探索は前回の探索と
         * 今回の探索で重複しているため，前回の結果の末尾を削除
         *
         * Since the search of leadIntersection->startIntersection
         * overlaps between the previous and this searches, delete
         * the end of the previous result.
         */
        if (route.intersections().size() >= 1
            && route.intersection(route.intersections().size() - 1)
                   == gates[n])
        {
            route.removeLastIntersection();
        }

        return gates[n];
    }
}

//======================================================================
void RouterBase::_beginLeg(const RoutingNode* previousApproach)
{
    // 非通過型CSで進入方向が変わる場合も引き継がない．
    // A dead-end charging station can change the starting direction.
    _approaches.erase(
        remove_if(_approaches.begin(), _approaches.end(), [&](const Approach& a) {
            return a.node != previousApproach || a.node != _startNode;
        }),
        _approaches.end());
}

//======================================================================
bool RouterBase::_canAcceptGoal(const RoutingNode* node)
{
    const auto* approach = node->lowestNode();
    if (!_isNodeIdIncluded(approach, _goalNodes))
    {
        return false;
    }
    for (const auto& checked : _approaches)
    {
        if (checked.node == approach)
        {
            return checked.accepted;
        }
    }

    const bool allowed = approach->permitsPassing(*_vehicleType);
    const double probability = approach->probability(*_vehicleType);
    if (allowed && probability >= 1.0)
    {
        return true;
    }
    const bool sample = allowed && probability > 0.0;
    const double draw = sample ? _rng->uniform() : 0.0;
    const bool accepted = sample && draw <= probability;
    _approaches.push_back({approach, draw, accepted});
    return accepted;
}

//======================================================================
vector<const Intersection*> RouterBase::_cacheableApproaches() const
{
    // 前区間から引き継ぐ抽選値を使った転向判定は通常探索に任せる．
    // A cached leg cannot evaluate the outgoing turn with a carried draw.
    if (!_startNode->permitsPassing(*_vehicleType)
        || _startNode->probability(*_vehicleType) != 1.0)
    {
        return {};
    }

    vector<const Intersection*> origins;
    origins.reserve(_goalNodes.size());
    for (const auto* node : _goalNodes)
    {
        if (!node->permitsPassing(*_vehicleType))
        {
            continue;
        }
        const double p = node->probability(*_vehicleType);
        if (p <= 0.0)
        {
            continue;
        }
        // 確率1の迂回路だけを再利用すると中間確率の候補が試されない．
        // Reusing only a deterministic detour would suppress a stochastic choice.
        if (p != 1.0)
        {
            return {};
        }
        origins.push_back(node->section()->intersection(!node->isUp()));
    }
    return origins;
}

//======================================================================
bool RouterBase::_passesTraversalChecks(
    const RoutingNode* node, const RoutingLink* link) const
{
    // 禁止された通過には費用計算も確率抽選も行わない。
    // Reject prohibited passages before scoring or drawing a traversal probability.
    if (!_permitsPassage(link) || !node->permitsPassing(*_vehicleType)
        || !link->permitsPassing(*_vehicleType))
    {
        return false;
    }

    const double probability = min(
        node->probability(*_vehicleType), link->probability(*_vehicleType));

    // 同じ進入単路で再抽選せず，転向を含む最小確率を同じ乱数で判定する．
    // Check the turn against the same draw used for the approach.
    for (const auto& checked : _approaches)
    {
        if (checked.node == node->lowestNode())
        {
            return checked.accepted && probability > 0.0 && checked.draw <= probability;
        }
    }

    // 最下層では結果が確定している場合に乱数消費を増やさない．
    // At rank zero, only a non-deterministic choice needs a new draw.
    if (node->networkRank() == 0)
    {
        if (probability <= 0.0)
        {
            return false;
        }
        if (probability >= 1.0)
        {
            return true;
        }
    }

    // 上位層の抽選回数は維持する．乱数が0でも確率0のリンクは棄却する．
    // Preserve the higher-rank draw count. A draw of zero cannot admit p = 0.
    const double draw = _rng->uniform();
    return probability > 0.0 && draw <= probability;
}

//======================================================================
void RouterBase::_findStartNode(
    const Intersection* from, const Intersection* next)
{

    const Section* section = from->nextSection(next);
    bool           isUp    = section->isUp(from, next);
    _startNode
        = AppMates::getRouterManager().routingNetwork(0)->convertS2N(
            section, isUp);
}

//======================================================================
void RouterBase::_findGoalNodes(
    const Intersection* goal, const vector<const Intersection*>& gates,
    int gateIndex)
{
    _goalNodes.clear();

    for (int i = 0; i < goal->numNexts(); i++)
    {
        const RoutingNode* goalNode = NULL;

        if (goal->numIn(i) == 0)
        {
            // goalへ進入不可の単路は無視
            // Ignore section that cannot enter the goal
            continue;
        }

        if (gateIndex < static_cast<int>(gates.size()) - 2
            && goal->next(i) == gates[gateIndex + 2])
        {
            /*
             * gates[gateIndex+1](=goal)とgates[gateIndex+2]が隣接する
             * 場合には，この探索の次の，gates[gateIndex+1]をstartとする
             * 探索において，startとgoalを直接接続する単路を選択したい．
             * そのためには，gates[i+1]をgoalとする探索でgates[i+2]->
             * gates[i+1]をゴールとしてはならない．
             *
             * ただし隣接する交差点A, BがA->B->Aのようにgateとして指定
             * されている場合はこの限りではない．先に指定されたA->Bを
             * 優先してそれらを直接接続する単路を選び，B->Aはそれ以外の
             * 単路となる．
             *
             * Uターンを許可する場合はこのif文に条件を加える必要がある
             * かもしれない．
             *
             * If gates[gateIndex+1](=goal) and gates[gateIndex+2] are
             * adjacent to,  want to select the section connecting them
             * directly in the search following this search, starting
             * with gates[gateIndex+1]. For that reason, the section
             * gates[i+2]->gates[i+1] should not be the goal in the
             * search with gates[i+1] as the goal.
             *
             * However, this does not apply if adjacent intersections
             * A and B are specified as gates like A->B->A. Prioritize
             * A->B specified earlier and choose the section connecting
             * them directly, and choose other sections for B->A.
             *
             * It may be necessary to add conditions to the if-statement
             * in the case U-turns are allowed.
             */

            if (goal->next(i) != gates[gateIndex])
            {
                continue;
            }
        }

        const Section* section = goal->nextSection(i);
        goalNode               = AppMates::getRouterManager()
                       .routingNetwork(0)
                       ->convertS2N(
                           section, section->isUp(goal->next(i), goal));
        assert(goalNode);
        _goalNodes.push_back(goalNode);
    }
}

//======================================================================
bool RouterBase::_isNodeIdIncluded(
    const RoutingNode*                node,
    const vector<const RoutingNode*>& container) const
{
    for (auto itr : container)
    {
        if (node->id() == itr->id())
        {
            return true;
        }
    }
    return false;
}

//======================================================================
vector<const Intersection*> RouterBase::_convertNodesToIntersections(
    vector<RoutingNode*>& routingNodes)
{
    vector<const Intersection*> result;
    for (auto itr : routingNodes)
    {
        result.emplace_back(itr->section()->intersection(itr->isUp()));
    }
    return result;
}

//======================================================================
bool RouterBase::_loadCache(
    RouteCacheContainer* container, const Intersection* from,
    const Intersection* next, const Intersection* goal,
    const vector<const Intersection*>& approaches,
    Route& result_route) const
{
    RouteKeyBase key(*_vehicleType, _weights, from, next, goal);
    return container->searchRouteCache(_id, &key, approaches, result_route);
}

//======================================================================
void RouterBase::_saveCache(
    RouteCacheContainer* container, const Intersection* from,
    const Intersection* next, const Intersection* goal,
    const Route& route) const
{
    RouteKeyBase* key
        = new RouteKeyBase(*_vehicleType, _weights, from, next, goal);
    container->addRouteCache(_id, key, route);
}

//======================================================================
void RouterBase::_resetStatus()
{
    _leavingChargingStop = false;
    _approaches.clear();
    _weights[0] = 1;
    for (unsigned int i = 1; i < VEHICLE_ROUTING_PARAMETER_SIZE; i++)
    {
        _weights[i] = 0;
    }
    _id          = "0";
    _vehicleType = nullptr;
    _rng         = nullptr;
}

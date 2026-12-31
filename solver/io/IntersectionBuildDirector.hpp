/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file IntersectionBuildDirector.hpp
 */
#ifndef __INTERSECTION_BUILD_DIRECTOR_HPP__
#define __INTERSECTION_BUILD_DIRECTOR_HPP__
#include "LaneBundleBuildDirector.hpp"
#include "../CSNodeBase.hpp"
#include "../RoadMap.hpp"
#include <cstddef>
#include <fstream>
#include <string>
#include <unordered_map>

class RoadMapBuilder;

//######################################################################
/**
 * @~japanese 交差点の生成を指示する
 * @~english  Direct generation of intersections
 * @~
 * @ingroup Initialization IO RoadNetwork
 * @see LaneBundleBuildDirector
 */
class IntersectionBuildDirector : public LaneBundleBuildDirector
{
public:
    IntersectionBuildDirector(RoadMap* roadMap, RoadMapBuilder* builder)
        : LaneBundleBuildDirector(roadMap, builder) {};
    virtual ~IntersectionBuildDirector() {};

    //==================================================================
    /**
     * @~japanese
     * ファイルを読み込んで交差点を生成し基本設定を行う
     *
     * @~english
     * Load file to generate intersections and set essential property
     */
    bool buildIntersections();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /**
     * @~japanese
     * @name buildIntersections()で呼ばれるprivate関数
     *
     * @~english
     * @name Private functions called in buildIntersections()
     */
    ///@{
private:
    // 正規化した交差点IDごとの入力行番号。0は座標が未指定。
    // Physical input lines by normalized ID. Zero means no position yet.
    struct InputLines
    {
        std::size_t network;
        std::size_t position;
    };
    using SourceLines = std::unordered_map<std::string, InputLines>;

    /**
     * @~japanese CSリストを生成する [EV]
     * @~english  Generate CS List
     */
    bool _generateCSList();

    /**
     * @~japanese 交差点を生成する
     * @~english  Generate intersections
     */
    bool _generateIntersections(SourceLines& lines);

    /**
     * @~japanese 隣接する交差点を設定する
     * @~english  Set adjacent intersections
     */
    bool _setAdjacentIntersections(const SourceLines& lines);

    /**
     * @~japanese
     * 交差点の代表点(中心点)の座標を設定する
     *
     * @~english
     * Set coordinates of the representative point (center point)
     * of intersection
     */
    bool _setPositions(SourceLines& lines);

    // CSの行き止まりを判定し、CSインスタンスに登録する [EV]
    bool _setCSDeadend();

    ///@}

    //==================================================================
public:
    /**
     * @~japanese 接続する単路部を設定する
     * @~english  Set incident sections
     */
    bool setIncidentSections();

    //==================================================================
    /**
     * @~japanese 交差点の内部構造に関する情報を設定する
     *
     * IntersectionBuilderに情報を格納するのみで，交差点の設定は
     * まだ行わない
     *
     * @~english  Set internal structure information of intersections
     *
     * Just store information in IntersectionBuilder, not configure
     * intersections yet
     */
    virtual bool setInternalInfo();

    //++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++++
    /**
     * @~japanese
     * @name setInternalInfo()で呼ばれるprivate関数
     *
     * @~english
     * @name Private functions called in setInternalInfo()
     */
    ///@{
protected:
    /**
     * @~japanese 交差点の歩道幅を設定する
     * @~english  Set intersection sidewalk width
     */
    bool _setWalkWidth();

    /**
     * @~japanese
     * 交差点の相対方向，幾何形状 (頂点座標)，Lane接続を設定する
     *
     * @~english
     * Set relative direction, geometry (vertex coordinates),
     * and lane connections of intersections
     */
    bool _setInternalStructure(bool readsFile);
    ///@}

    //==================================================================
protected:
    // 道路形状による通過可否の判定まで入力行番号を保持する。
    // Keep the source line until the station topology is known.
    struct CSListVal
    {
        int capacity;
        int waitingSpaces {-1};
        double ratingPower;
        CSNodeBase::PassagePolicy policy {CSNodeBase::PassagePolicy::Auto};
        double passageMetres {0};
        double passageSeconds {0};
        CSNodeBase::PowerBasis powerBasis {CSNodeBase::PowerBasis::Battery};
        double efficiency {1};
        std::size_t lineNumber;
    };
    std::unordered_map<std::string, CSListVal> _csList {};
};

#endif //__INTERSECTION_BUILD_DIRECTOR_HPP__

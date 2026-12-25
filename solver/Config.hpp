/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file Config.hpp
 */
#ifndef __CONFIG_HPP__
#define __CONFIG_HPP__
#include <cstdint>

//======================================================================
/**
 * @~japanese @name 円周率の定義
 * @~english  @name Define PI
 */
///@{
#ifndef M_PI
constexpr double M_PI = 3.14159265358979323846; ///< \f$ \pi \f$
#endif
#ifndef M_PI_2
constexpr double M_PI_2 = 1.57079632679489661923; ///< \f$ \pi/2 \f$
#endif
#ifndef M_PI_4
constexpr double M_PI_4 = 0.78539816339744830962; ///< \f$ \pi/4 \f$
#endif
#ifndef M_1_PI
constexpr double M_1_PI = 0.31830988618379067154; ///< \f$ 1/\pi \f$
#endif
#ifndef M_2_PI
constexpr double M_2_PI = 0.63661977236758134308; ///< \f$ 2/\pi \f$
#endif
///@}

/** @name 電力消費に関わる物理量の定義 */
//@{
#ifndef GRA
constexpr double GRA = 9.80665;  //< g
#endif
#ifndef RHO
constexpr double RHO = 1.205;    //< Rho 20℃のとき
#endif
// 補機の互換値。従来の200 J / 100 msに相当し、実車の定格ではない。
// Compatibility setting from 200 J per 100 ms, not a measured rating.
constexpr double DEFAULT_EV_AUXILIARY_W = 2000.0;
//@}

//======================================================================
/**
 * @~japanese @name 識別番号の桁数
 * @~english  @name Number Digits of ID number
 */
///@{

/**
 * @~japanese 交差点 (Intersection) の識別番号
 * @~english  Intersection ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_INTERSECTION = 6;

/**
 * @~japanese 単路部 (Section) の識別番号
 * @~english  Section ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_SECTION
    = (NUM_FIGURE_FOR_INTERSECTION * 2);

/**
 * @~japanese サブセクション (SubSection) の識別番号
 * @~english  SubSection ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_SUBSECTION = 2;

/**
 * @~japanese レーン (Lane) の識別番号
 * @~english  Lane ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_LANE = 8;

/**
 * @~japanese
 * コネクタ (Connector) のグローバル識別番号 (表示用)
 *
 * @note
 * 描画時のみ用いられる．実際の識別番号はコネクタが生成されるたびに
 * "コネクタ総数 + 1" で与えられる．
 *
 * @~english
 * Connector (global ID number - for drawing)
 *
 * @note
 * Used only when drawing. The actual ID number is given
 * "total num. of generated connectors + 1" each time it is generated.
 */
constexpr unsigned int NUM_FIGURE_FOR_CONNECTOR_GLOBAL = 2;

/**
 * @~japanese コネクタのローカル識別番号
 * @~english  Connector (local ID number)
 */
constexpr unsigned int NUM_FIGURE_FOR_CONNECTOR_LOCAL = 4;

/**
 * @~japanese ODノードグループの識別番号
 * @~english  Group ID number of OD nodes
 */
constexpr unsigned int NUM_FIGURE_FOR_OD_GROUP = 6;

/**
 * @~japanese 経路探索用ネットワーク階層数
 * @~english  Number of network layers for routing
 */
constexpr unsigned int NUM_FIGURE_FOR_ROUTING_LAYER = 2;

/**
 * @~japanese 経路探索用ノードの識別番号
 * @~english  ID number of the node for routing
 */
constexpr unsigned int NUM_FIGURE_FOR_ROUTING_NODE
    = (NUM_FIGURE_FOR_ROUTING_LAYER + NUM_FIGURE_FOR_SECTION);

/**
 * @~japanese 経路探索用リンクの識別番号
 * @~english  ID number of the link for routing
 */
constexpr unsigned int NUM_FIGURE_FOR_ROUTING_LINK
    = (NUM_FIGURE_FOR_ROUTING_LAYER + NUM_FIGURE_FOR_SECTION);

/**
 * @~japanese 経路探索用リンクの重複識別用番号
 * @~english  A number to distinguish duplication for the link for routing
 */
constexpr unsigned int NUM_FIGURE_FOR_SAME_SUBID = 2;


/**
 * @~japanese 感知器の識別番号
 * @~english  Monitor ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_MONITOR = 6;

#ifdef INCLUDE_VEHICLES
/**
 * @~japanese 車両の識別番号
 * @~english  Vehicle ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_VEHICLE = 6;
#endif //INCLUDE_VEHICLES

#ifdef INCLUDE_PEDESTRIANS
/**
 * @~japanese 歩行者の識別番号
 * @~english  Pedestrian ID number
 */
constexpr unsigned int NUM_FIGURE_FOR_PEDESTRIAN = 6;
#endif // INCLUDE_PEDESTRIANS

/**
 * @~japanese
 * 時系列データのファイル名に用いる時刻の桁数
 *
 * @~english
 * Number of digits for time used in file names of historical data
 */
constexpr unsigned int NUM_FIGURE_FOR_TIMELINE_FILENAME = 10;

/**
 * @~japanese 時刻ステップ描画用桁数
 * @~english  Number of digits for displaying time step
 */
constexpr unsigned int NUM_FIGURE_FOR_DRAW_TIME = 6;

///@}

//======================================================================
/**
 * @~japanese @name 道路ネットワークに関する定数
 * @~english  @name Constants related to road network
 */
///@{

/**
 * @~japanese 横のレーンを探索するときの線分の長さ [m]
 * @~english  Length [m] of line segment when searching for side lanes
 */
constexpr double SEARCH_SIDE_LANE_LINE_LENGTH = 10.0;

///@}

//======================================================================
/**
 * @~japanese @name 信号に関する定数
 * @~english  @name Constants related to traffic lights
 */
///@{

/**
 * @~japanese スプリットの最大数
 * @~english  Max number of split
 */
constexpr unsigned int NUM_MAX_SPLIT = 20;

///@}

//======================================================================
/**
 * @~japanese @name エージェントに関する定数
 * @~english  @name Constants related to agents
 */
///@{

/**
 * @~japanese 道路経路探索とキャッシュで共有する先頭7列
 * @~english  Seven leading weights shared by road routing and the route cache
 */
constexpr unsigned int VEHICLE_ROUTING_PARAMETER_SIZE = 7;

/**
 * @~japanese
 * vehicleRoutingParam.txt の重みの列順と、重み付け前の入力単位
 *
 * @note
 * [cost] は重みで決まる一般化費用の単位。距離の重みは [cost/m]、
 * 走行、給電、待ちにはそれぞれ TIME、CS_TIME、CS_WAIT_TIME [cost/s] を使う。
 * 直進・左右折は物理的な交差点での移動1回ごとに重み [cost/回] を掛ける。
 * 価格の重みは入力価格1単位当たりの費用。
 *
 * @~english
 * Weight columns in vehicleRoutingParam.txt and units before weighting
 *
 * @note
 * [cost] denotes the generalized cost unit chosen by the weights.
 * Use [cost/m] for distance, [cost/movement] per junction and [cost] per price unit.
 * TIME, CS_TIME and CS_WAIT_TIME weight travel, service and waiting [cost/s].
 */
enum class RoutingParamIndex : unsigned int
{
    DISTANCE   = 0, // 走行距離 / travel distance [m]
    TIME       = 1, // 予想走行時間 / expected travel time [s]
    STRAIGHT   = 2, // 直進 / straight [count]
    LEFT_TURN  = 3, // 左折 / left turn [count]
    RIGHT_TURN = 4, // 右折 / right turn [count]
    CS_TIME    = 5, // 給電 / charging service [s]
    CS_YEN     = 6, // 設定価格 / price [unit of ChargerBase::prices()]
    CS_WAIT_TIME = VEHICLE_ROUTING_PARAMETER_SIZE // 構内待ち / queue wait [s]
};

// 8列目はCS選択専用。省略時は従来どおり待ち秒数をそのまま加算する。
// Column 8 is station-only. Omission preserves the legacy unit cost per second.
constexpr unsigned int VEHICLE_ROUTING_PROFILE_SIZE = VEHICLE_ROUTING_PARAMETER_SIZE + 1;
constexpr double DEFAULT_CS_WAIT_TIME_WEIGHT = 1.0;

/**
 * @~japanese リンク旅行時間算出用の車両数
 * @~english  Number of vehicles for link travel time calculation
 */
constexpr unsigned int VEHICLE_PASS_TIME_INTERSECTION = 10;

///@}

//======================================================================
/**
 * @~japanese @name エイリアス
 * @~english  @name Aliases
 */
///@{

/**
 * @~japanese
 * 9桁を保証するunsigned longのエイリアス
 *
 * @attention
 * 互換性のため宣言を残している
 *
 * @~english
 * Alias of unsigned long guaranteeing 9 digits
 *
 * @attention
 * Leave it for compatibility.
 */
using ulint = uint32_t;

///@}

#endif //__CONFIG_HPP__

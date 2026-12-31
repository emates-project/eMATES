/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
/**
 * @file VehicleScene.cpp
 */
#include "VehicleScene.hpp"
#include "VirtualLeader.hpp"
#include "Vehicle.hpp"
#include "AppMates.hpp"
#include "GVManager.hpp"
#include "RandomSeedManager.hpp"
#include "TimeManager.hpp"
#include <cmath>
#include <iostream>
#include <random>

using namespace std;

//======================================================================
VehicleScene::VehicleScene()
{
    _vehicle = nullptr;

    _leaders.clear();
    _desiredLaneTo        = nullptr;
    _adjLeader            = nullptr;
    _adjFollower          = nullptr;
    _interruptingLeader   = nullptr;
    _interruptingFollower = nullptr;
    _normalHeadway        = 1400.; // [ms] until initDriver()
    _desiredHeadway       = _normalHeadway;
}

//======================================================================
void VehicleScene::initDriver(unsigned int seed)
{
    // 特性別の局所乱数を使い、車両の乱数列やシード割当てを進めない。
    // Independent streams per trait. Leave vehicle RNG and seed allocation untouched.
    const auto draw = [seed](unsigned int tag) {
        seed_seq keys{AppMates::getRandomSeedManager().globalSeed(), seed, tag};
        minstd_rand engine(keys);
        return generate_canonical<double, 32>(engine);
    };
    const auto& gv = AppMates::getGVManager();
    if (gv.getFlag("FLAG_OUTPUT_MOTION_DIAGNOSTICS") || gv.getFlag("FLAG_OUTPUT_STOP_CAUSES"))
        _motion.reset(new MotionObservation);
    const double width = gv.getNumeric("DRIVER_HEADWAY_SPREAD_S");
    _normalHeadway = gv.laneChange().normalHeadwayS * 1000;
    _desiredHeadway = _normalHeadway;
    if (width > 0)
    {
        _normalHeadway = (gv.laneChange().normalHeadwayS + (2 * draw(0x48454144u) - 1) * width) * 1000;
        _desiredHeadway = _normalHeadway;
    }

    // 設定上限を超えない整数刻みから一様に選ぶ。
    // Sample whole ticks uniformly, including zero and rounding the cap down.
    const auto dt = AppMates::getTimeManager().unit();
    const double ticks = floor(gv.getNumeric("DRIVER_START_DELAY_MAX_S") * 1000 / dt);
    if (ticks > 0)
        _startDelay = static_cast<ulint>(draw(0x53544152u) * (ticks + 1)) * dt;
}

//======================================================================
void VehicleScene::clear()
{
    // 隣接車線の投影と前後車は同じ時刻の観測として破棄する。
    // A target projection expires with its gap observations.
    _desiredLaneTo = nullptr;
    _desiredDistanceTo = 0;
    _holdStart = false;
    _frontClearance = std::numeric_limits<double>::max();
    if (_motion) *_motion = MotionObservation();
    for (auto itr : _leaders)
    {
        delete itr;
    }
    _leaders.clear();
    _adjLeader            = nullptr;
    _adjFollower          = nullptr;
    _interruptingLeader   = nullptr;
    _interruptingFollower = nullptr;
}

//======================================================================
void VehicleScene::print(ostream& out) const
{
    stringstream ss;

    ss << "Virtual Leaders:" << endl;

    for (auto itr : _leaders)
    {
        ss << "\t";
        itr->print(ss);
    }
    ss << "DesiredHeadway: " << _desiredHeadway << endl;

    ss << "adjLeader:            ";
    if (_adjLeader)
    {
        ss << _adjLeader->id() << ", " << _adjLeaderDiff << endl;
    }
    else
    {
        ss << "NULL" << endl;
    }
    ss << "adjFollower:          ";
    if (_adjFollower)
    {
        ss << _adjFollower->id() << ", " << _adjFollowerDiff << endl;
    }
    else
    {
        ss << "NULL" << endl;
    }
    ss << "interruptingLeader:   ";
    if (_interruptingLeader)
    {
        ss << _interruptingLeader->id() << ", "
           << _interruptingLeaderDiff << endl;
    }
    else
    {
        ss << "NULL" << endl;
    }
    ss << "interruptingFollower: ";
    if (_interruptingFollower)
    {
        ss << _interruptingFollower->id() << ", "
           << _interruptingFollowerDiff << endl;
    }
    else
    {
        ss << "NULL" << endl;
    }

#pragma omp critical(out_critical)
    out << ss.str();
}

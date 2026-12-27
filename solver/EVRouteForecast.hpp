/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include "VehicleEV.hpp"
#include "VehicleEVEnergy.hpp"
#include "RouterBase.hpp"
#include "EVLinkEnergy.hpp"

class CSNodeBase;
class LinkFlowRecord;

// 既知の経路の再検査と代替経路の展開に同じ予測を使う。
// Replay and search share one forecast, including the approach to each junction.
class EVRouteForecast
{
public:
    using Status = VehicleEV::ChargingRouteTrial::Status;
    struct Energy
    {
        EVLinkEnergy::Estimate crossing;
        EVLinkEnergy::Estimate section;
    };
    struct State
    {
        ev_energy::RouteBudget budget;
        double timeMs;
        double speed; // 直前の単路の速度 [m/ms] / Incoming speed [m/ms]
        std::size_t nextGate;
        bool servedHere;
    };

    EVRouteForecast(const VehicleEV& ev, const Intersection* target,
                    const std::vector<const Intersection*>& gates, double targetJ = -1);
    State initial() const;
    Status finish(const State& state, const Intersection* approach, const Intersection* exit,
                  VehicleEV::ChargingRouteTrial* trial) const;

    // 指定の訪問での充電を含めて次の停止線まで進める。初回だけ進入元なし。
    // Advance to the next stop line, including designated service. No approach on step one.
    Status advance(State& state, const Intersection* previous, const Intersection* from,
                   const Intersection* to, const Section*& failed,
                   VehicleEV::ChargingRouteTrial::Visit* visit = nullptr,
                   Energy* energy = nullptr) const;

    // 当初経路での予測不足を受け、同じ重みで到達可能な経路を探す。
    // Retry a rejected trial with its original road weights and approach draws.
    void findAlternative(RouterBase& router, RouterBase::TrialDraws& draws,
                         const Intersection* rear, const Intersection* target,
                         VehicleEV::ChargingRouteTrial& result) const;

private:
    EVLinkEnergy::Estimate _estimate(const LinkFlowRecord* flow, int movement,
                                     double physicalJ) const;
    const ulint _decisionMs;
    const std::size_t _threshold;
    const VehicleEV& _ev;
    const VehicleEVBodyProperty& _body;
    const CSNodeBase* _station;
    const std::vector<const Intersection*>& _gates;
    std::size_t _service;
    double _targetJ;
};

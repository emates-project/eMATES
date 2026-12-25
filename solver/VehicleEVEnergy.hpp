#pragma once

#include "Config.hpp"
#include "EVDrivetrain.hpp"
#include "VehicleEVBodyProperty.hpp"
#include <algorithm>
#include <cmath>

namespace ev_energy
{
    // 各区間の予測消費 [J] を走行順に適用し、後続の回生・給電は先取りしない。
    // Apply predicted use [J] in order. Never borrow from later charging or recovery.
    struct RouteBudget
    {
        double remainingJ;
        double capacityJ;
        double reserveJ;

        bool consume(double demandJ)
        {
            if (!std::isfinite(demandJ) || remainingJ <= 0 || remainingJ < reserveJ)
            {
                return false;
            }
            remainingJ = std::min(capacityJ, remainingJ - demandJ);
            return remainingJ > 0 && remainingJ >= reserveJ;
        }
    };

    // 車輪での1ステップの仕事 [J]。駆動系効率・回生・補機を適用する前の値。
    // Wheel work per step [J], before drivetrain losses, regeneration and auxiliaries.
    struct WheelWork
    {
        double rollingJ;
        double dragJ;
        double gradeJ;
        double inertiaJ;

        double totalJ() const { return rollingJ + dragJ + gradeJ + inertiaJ; }
    };

    // Fiori, Ahn & Rakha (2016), Applied Energy 168, S030626191630085X.
    // 交通側の単位は変えず、運動方程式の入口でSI単位に揃える。
    // Convert the traffic model's units here. Each force [N] acts over distance [m].
    inline WheelWork wheelWork(
        const VehicleEVBodyProperty& body, double velocityMPerMs,
        double accelMPerMs2, double gradePercent, double unitMs)
    {
        const double speed = velocityMPerMs * 1000.0; // m/s
        const double accel = accelMPerMs2 * 1e6;     // m/s²
        const double distance = speed * (unitMs / 1000.0);
        const double theta = std::atan(gradePercent / 100.0);
        const double mass = body.bodyWeight();
        const double gear = body.finalGearRatio();
        // Equivalent rotating mass, Maia et al. (2015), S0957417415004662.
        const double rotation = 0.04 + 0.0025 * gear * gear;
        return {
            body.coeffRollingFriction() * mass * GRA * std::cos(theta) * distance,
            0.5 * RHO * body.coeffDrag() * body.frontalProjectedArea()
                * speed * speed * distance,
            mass * GRA * std::sin(theta) * distance,
            (1.0 + rotation) * mass * accel * distance
        };
    }

    // Fiori et al. (2016), coefficient 0.0411 [m/s²]. Zero is the limiting value.
    inline double legacyRecoveryRate(double accelMPerMs2)
    {
        const double magnitude = std::abs(accelMPerMs2) * 1e6;
        return magnitude > 0 ? std::exp(-0.0411 / magnitude) : 0.0;
    }

    // 走行と経路予測で同じ順序で変換・電力制限・補機相殺を行う。
    // Shared by motion and forecasts. Battery bounds are applied by the caller.
    inline DrivingEnergy drivingEnergy(
        const VehicleEVBodyProperty& body, double workJ, double speedMPerMs,
        double accelMPerMs2, double durationMs, double soc, double accessoryW)
    {
        DrivingEnergy e;
        e.wheelJ = workJ;
        e.auxiliaryJ = accessoryW * (durationMs / 1000.0);
        if (workJ == 0 || durationMs <= 0) return e;
        const auto* model = body.drivetrain();
        const auto value = [&](const Table& table) {
            // J / ms = kW. SoC belongs to the start of the step or forecast leg.
            return table.lookup(speedMPerMs * 3600.0, std::abs(workJ) / durationMs, soc);
        };
        if (workJ > 0)
        {
            const double efficiency = model && !model->drive.empty()
                ? value(model->drive) : body.mechanicalLoss();
            e.propulsionJ = workJ / efficiency;
        }
        else
        {
            const double efficiency = model && !model->regen.empty()
                ? value(model->regen) : legacyRecoveryRate(accelMPerMs2);
            e.convertedJ = -workJ * efficiency;
            e.recoveredJ = model && !model->limit.empty()
                ? std::min(e.convertedJ, value(model->limit) * durationMs) : e.convertedJ;
        }
        return e;
    }

    // 等速区間の予測 [J]。回生効率表の指定時は等速降坂でも回生可能。
    // Steady downhill recovery requires an explicit regeneration table.
    inline double cruiseDemandJ(const VehicleEVBodyProperty& body, double speedMPerMs,
                                double gradePercent, double durationMs, double accessoryW,
                                double soc = 0)
    {
        const double work = wheelWork(body, speedMPerMs, 0, gradePercent, durationMs).totalJ();
        return drivingEnergy(body, work, speedMPerMs, 0, durationMs, soc, accessoryW).demandJ();
    }
}

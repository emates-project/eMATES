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

    struct SectionForecast
    {
        double demandJ;
        double durationMs;
        double exitSpeed; // m/ms
        double launchJ;

        // 後半の降坂回生は発進の電力に充当しない。
        // A later descent cannot fund the initial acceleration.
        bool consume(RouteBudget& budget) const
        {
            return budget.consume(launchJ) && budget.consume(demandJ - launchJ);
        }
    };

    // 現在速度から車種別の最大加速度で巡航速度まで加速。残距離で打ち切る。
    // Accelerate from the known speed, capped by the remaining distance and cruise speed.
    // No assumed stop or braking credit when already at or above the forecast speed.
    inline SectionForecast firstSection(
        const VehicleEVBodyProperty& body, double start, double cruise,
        double metres, double grade, double accessoryW, double soc, double minMs = 0)
    {
        const double a = body.maxAcceleration(); // m/ms²
        const double average = minMs > 0 ? std::min(cruise, metres / minMs) : cruise;
        if (!(a > 0 && start >= 0 && start < average && metres > 0))
        {
            const double ms = metres > 0 ? metres / average : 0;
            return {cruiseDemandJ(body, average, grade, ms, accessoryW, soc), ms, average, 0};
        }
        if (minMs > 0)
        {
            // 実績時間には加速も含まれる。距離 = vT − (v−v0)²/(2a) を解く。
            // Observed duration includes acceleration. Solve for the cruise speed v.
            const double extra = metres - start * minMs;
            const double discriminant = minMs * minMs - 2 * extra / a;
            if (discriminant >= 0)
                cruise = std::min(cruise, start + 2 * extra / (minMs + std::sqrt(discriminant)));
        }
        const double end = std::min(cruise, std::sqrt(start * start + 2 * a * metres));
        const double mean = (start + end) / 2;
        const double distance = end < cruise ? metres
            : std::min(metres, mean * (end - start) / a);
        const double accelMs = distance / mean;
        const double cruiseMs = (metres - distance) / cruise;
        // 平均速度で慣性仕事は運動エネルギー差に一致。空気抵抗は距離平均。
        // Mean speed gives the kinetic energy change. Integrate drag over distance.
        auto work = wheelWork(body, mean, a, grade, accelMs);
        work.dragJ *= (start * start + end * end) / (2 * mean * mean);
        const auto launch = drivingEnergy(
            body, work.totalJ(), mean, a, accelMs, soc, accessoryW);
        const double steady = cruiseDemandJ(body, cruise, grade, cruiseMs, accessoryW, soc);
        return {launch.demandJ() + steady, accelMs + cruiseMs, end, launch.demandJ()};
    }
}

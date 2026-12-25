#pragma once

#include "Config.hpp"
#include "VehicleEVBodyProperty.hpp"
#include <cmath>

namespace ev_energy
{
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
}

#pragma once

#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <vector>

namespace ev_energy
{
    // 車種ごとの直交格子。軸は車速 [km/h]、車輪仕事率の絶対値 [kW]、SoC [0,1]。
    // Rectangular grid per EV type, indexed by km/h, absolute wheel kW and usable SoC.
    class Table
    {
    public:
        enum class Kind { Drive, Regen, Limit };
        explicit Table(Kind kind) : _kind(kind) {}

        // Build once during initialization. All vehicles share the prepared data.
        bool add(double kmh, double wheelKW, double soc, double value,
                 const std::string& source = "");
        bool prepare();
        bool empty() const { return _values.empty(); }
        const std::string& source() const { return _source; }
        double lookup(double kmh, double wheelKW, double soc) const;

    private:
        Kind _kind;
        std::string _source;
        std::map<std::array<double, 3>, double> _samples;
        std::array<std::vector<double>, 3> _axes;
        std::vector<double> _values;
    };

    struct Drivetrain
    {
        Table drive {Table::Kind::Drive};
        Table regen {Table::Kind::Regen};
        Table limit {Table::Kind::Limit};
    };

    // 走行1刻みの収支 [J]。電池の上下限適用前。外部充電は別に記録する。
    // One road step [J] before battery bounds. Station charging is separate.
    struct DrivingEnergy
    {
        double wheelJ = 0;       // signed work at the wheels
        double propulsionJ = 0;  // battery demand from positive work
        double convertedJ = 0;   // negative work converted to electrical energy
        double recoveredJ = 0;   // after the power cap, before auxiliary demand
        double auxiliaryJ = 0;

        double limitedJ() const { return convertedJ - recoveredJ; }
        double auxiliaryFromRegenJ() const { return std::min(recoveredJ, auxiliaryJ); }
        double demandJ() const { return propulsionJ - recoveredJ + auxiliaryJ; }
    };
}

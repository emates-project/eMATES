#include "EVDrivetrain.hpp"
#include <cassert>
#include <cmath>
#include <limits>

namespace ev_energy
{
    bool Table::add(double kmh, double wheelKW, double soc, double value,
                    const std::string& source)
    {
        if (!_values.empty() || (!_samples.empty() && source != _source)
            || !std::isfinite(kmh) || kmh < 0 || !std::isfinite(wheelKW) || wheelKW < 0
            || !(soc >= 0 && soc <= 1) || !std::isfinite(value) || value < 0
            || (_kind == Kind::Drive && value == 0)
            || (_kind != Kind::Limit && value > 1))
        {
            return false;
        }
        if (_samples.empty()) _source = source;
        return _samples.emplace(std::array<double, 3>{{kmh, wheelKW, soc}}, value).second;
    }

    bool Table::prepare()
    {
        if (_samples.empty()) return true;
        // Check completeness before allocating the dense grid. Duplicate keys
        // were rejected on insertion. Map order has SoC varying fastest.
        std::size_t count = 1;
        for (std::size_t i = 0; i < _axes.size(); ++i)
        {
            auto& axis = _axes[i];
            for (const auto& entry : _samples) axis.push_back(entry.first[i]);
            std::sort(axis.begin(), axis.end());
            axis.erase(std::unique(axis.begin(), axis.end()), axis.end());
            if (count > _samples.size() / axis.size()) return false;
            count *= axis.size();
        }
        if (count != _samples.size()) return false;
        _values.reserve(count);
        for (const auto& entry : _samples) _values.push_back(entry.second);
        _samples.clear();
        return true;
    }

    namespace
    {
        struct Interval
        {
            std::size_t lo, hi;
            double fraction;

            double blend(double a, double b) const { return a + fraction * (b - a); }
        };

        // 範囲外は端点に固定。1点だけの軸は定数とする。
        // Clamp at both ends. A single knot makes the axis constant.
        Interval bracket(const std::vector<double>& axis, double x)
        {
            if (x <= axis.front()) return {0, 0, 0};
            const auto last = axis.size() - 1;
            if (x >= axis.back()) return {last, last, 0};
            const std::size_t hi = std::upper_bound(axis.begin(), axis.end(), x) - axis.begin();
            const auto lo = hi - 1;
            return {lo, hi, (x - axis[lo]) / (axis[hi] - axis[lo])};
        }
    }

    double Table::lookup(double kmh, double wheelKW, double soc) const
    {
        assert(!empty());
        if (!std::isfinite(kmh) || !std::isfinite(wheelKW) || !std::isfinite(soc))
        {
            return std::numeric_limits<double>::quiet_NaN();
        }
        if (_values.size() == 1) return _values.front();
        const auto speed = bracket(_axes[0], kmh);
        const auto power = bracket(_axes[1], wheelKW);
        const auto charge = bracket(_axes[2], soc);
        const auto at = [&](std::size_t i, std::size_t j) {
            const auto offset = (i * _axes[1].size() + j) * _axes[2].size();
            return charge.blend(_values[offset + charge.lo], _values[offset + charge.hi]);
        };
        const auto atSpeed = [&](std::size_t i) {
            return power.blend(at(i, power.lo), at(i, power.hi));
        };
        return speed.blend(atSpeed(speed.lo), atSpeed(speed.hi));
    }
}

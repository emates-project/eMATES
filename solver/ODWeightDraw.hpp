#ifndef EMATES_OD_WEIGHT_DRAW_HPP
#define EMATES_OD_WEIGHT_DRAW_HPP

#include <cmath>

// 正の重みを入力順に足し、各候補に [下端, 上端) を割り当てる。
// Walk the candidates in the same order as the sum of their weights.
// uniform() includes 1, so cap the ticket just below the total.
class ODWeightDraw
{
public:
    ODWeightDraw(double total, double unit) : _ticket(total * unit)
    {
        if (_ticket >= total)
        {
            _ticket = std::nextafter(total, 0.0);
        }
    }

    bool selects(double weight)
    {
        const double lower = _upper;
        _upper += weight;
        return lower <= _ticket && _ticket < _upper;
    }

private:
    double _ticket;
    double _upper = 0;
};

#endif

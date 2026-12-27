/* ******************************************************************
 * Copyright 2014-2026 ADVENTURE Project
 * All Rights Reserved
 * ****************************************************************** */
#pragma once

#include <cstdint>
#include <string>

// 1台のEVが充電先に向かう間の要求。時刻はシミュレーション開始からのms。
// One EV heading to a station. All times are milliseconds from simulation start.
class ChargingDecisionSchedule
{
public:
    using Time = std::uint64_t;
    enum Reason : unsigned
    {
        Initial = 1, Ordinary = 2, Periodic = 4, Information = 8,
        Deferred = 16, Closed = 32, Infeasible = 64
    };
    struct Request
    {
        Time requested = 0;
        unsigned reasons = 0;
    };

    static bool elapsed(Time now, Time since, Time interval)
    {
        return now >= since && now - since >= interval;
    }

    void request(Reason reason, Time at)
    {
        if (!_pending.reasons || at < _pending.requested) _pending.requested = at;
        _pending.reasons |= reason;
    }

    // 最初の未処理期限を流出時に計算する。刻み幅に依存しない。
    // Compute the first missed deadline lazily at an exit, independent of step size.
    void periodic(Time now, Time period, bool stagger, const std::string& id)
    {
        if (!period || !_decided) return;
        Time phase = 0;
        if (stagger)
        {
            // 連番の車両IDを周期上に分散させ、車両の乱数列は消費しない。
            // Spread sequential IDs over the period without consuming vehicle draws.
            std::uint32_t serial = 0;
            for (unsigned char digit : id) serial = serial * 10u + digit - '0';
            phase = (Time(serial * 2654435761u) * period) >> 32;
        }
        Time next = _last - _last % period + phase;
        if (next <= _last) next += period;
        if (next <= now) request(Periodic, next);
    }

    Request take(Time now, Time minimum)
    {
        // 閉鎖・到達不能は最小間隔を待たない。重複要求は1回だけ処理する。
        // Closure and infeasibility bypass the interval. Consume all reasons once.
        const bool urgent = _pending.reasons & (Initial | Closed | Infeasible);
        if (!_pending.reasons || (_decided && !urgent && !elapsed(now, _last, minimum)))
        {
            return {};
        }
        const Request result = _pending;
        _pending = {};
        _decided = true;
        _last = now;
        return result;
    }

    bool pending() const { return _pending.reasons != 0; }
    bool decided() const { return _decided; }
    Time last() const { return _last; }

private:
    Request _pending;
    bool _decided = false;
    Time _last = 0;
};

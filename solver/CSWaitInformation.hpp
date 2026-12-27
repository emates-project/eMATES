#pragma once

#include <cstdint>

// 観測・配信時刻 [ms] は配信済みの値にのみ付ける。秒数は採点に使う値。
// Timestamps [ms] describe a delivered report. Seconds are the value used for scoring.
struct CSWaitInformation
{
    enum class Status { Live, NoObservation, Pending, Uninformed, Delivered, Expired, Unavailable };
    Status status;
    double seconds;
    std::uint64_t observationMs;
    std::uint64_t deliveryMs;

    const char* name() const
    {
        switch (status)
        {
        case Status::Live:          return "live";
        case Status::NoObservation: return "no_observation";
        case Status::Pending:       return "pending";
        case Status::Uninformed:    return "uninformed";
        case Status::Delivered:     return "delivered";
        case Status::Expired:       return "expired";
        case Status::Unavailable:   return "unavailable";
        }
        return "unknown";
    }
};

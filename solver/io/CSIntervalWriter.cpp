#include "CSIntervalWriter.hpp"
#include "../AppMates.hpp"
#include "../CSNodeFast.hpp"
#include "../FileManager.hpp"
#include "../GVManager.hpp"
#include "../RoadMap.hpp"
#include "../TimeManager.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>

namespace
{
    constexpr auto key = "RESULT_CS_INTERVAL_FILE";

    std::ostream& output()
    {
        return *AppMates::getFileManager().getOFStream(
            AppMates::getGVManager().getString(key));
    }
}

void CSIntervalWriter::prepareFile()
{
    AppMates::getGVManager().requireDistinctFile(key);
    output() << std::setprecision(std::numeric_limits<double>::max_digits10)
             << "end_ms,interval_ms,cs_id,charging,waiting,on_site,battery_power_kw,"
                "battery_energy_kwh,estimated_wait_s,report_status,reported_wait_s,"
                "observation_ms,delivery_ms\n";
}

void CSIntervalWriter::writeStep(const RoadMap& map)
{
    auto& clock = AppMates::getTimeManager();
    auto& out = output();
    for (const auto* cs : map.csNodes())
    {
        // 列の先頭から口数までが接続中。電力量は刻み途中の退庫分も含む。
        // The first EVs occupy ports. Energy also includes EVs released this step.
        const auto total = cs->onSiteCount();
        const auto charging = std::min(total, static_cast<std::size_t>(cs->capacity()));
        const double joules = cs->instantaneousCharge();
        out << clock.time() << ',' << clock.unit() << ',' << cs->id() << ','
            << charging << ',' << total - charging << ',' << total << ','
            << joules / clock.unit() << ',' << joules / 3600000.0 << ',';

        // 行動前の予測 [s] と配信済みの値を区別し、代替値は記録しない。
        // Keep pre-action forecasts [s] separate from reports. Exclude fallbacks.
        if (const auto* fast = dynamic_cast<const CSNodeFast*>(cs))
        {
            const auto estimate = fast->estimatedWaitingTime();
            if (std::isfinite(estimate)) out << estimate;
            const auto report = fast->waitingInformation(true, clock.time());
            out << ',' << report.name() << ',';
            if (report.status == CSWaitInformation::Status::Delivered)
                out << report.seconds << ',' << report.observationMs << ',' << report.deliveryMs;
            else
                out << ",,";
        }
        else
            out << ",not_applicable,,,";
        out << '\n';
    }
}

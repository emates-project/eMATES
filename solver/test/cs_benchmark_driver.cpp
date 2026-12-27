// Replay selection on one frozen approach. No output path performs a second search.
#include "cs_benchmark.hpp"
#include "charging_fixture.hpp"
#include "../AppCalc.hpp"
#include "../ObjectManager.hpp"
#include "../RoadMap.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../VehicleGlobalRoute.hpp"
#include "../VehicleLocation.hpp"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <sstream>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#endif

namespace cs_benchmark
{
    thread_local Counters* counters = nullptr;
    thread_local unsigned long long roadDraws = 0;

    struct Row
    {
        const Intersection* target;
        bool valid;
        double total;
        std::string fields;
    };

    // The driver is single-threaded. Search counters are local to its owning thread.
    std::vector<Row> rows;
    bool paths = false;

    std::string peakRssKiB()
    {
#if defined(__unix__) || defined(__APPLE__)
        struct rusage usage;
        if (!getrusage(RUSAGE_SELF, &usage) && usage.ru_maxrss > 0)
        {
#ifdef __APPLE__
            return std::to_string(usage.ru_maxrss / 1024);
#else
            return std::to_string(usage.ru_maxrss);
#endif
        }
#endif
        return {};
    }

    void record(const VehicleEV::ChargingRouteTrial& trial, const VehicleEV::CSCost& cost,
                bool finalist)
    {
        const auto* target = trial.target;
        const bool station = dynamic_cast<const CSNodeBase*>(target);
        const bool valid = trial.valid() && cost.total() < charging_choice::maxCost;
        std::ostringstream values;
        const bool terminal = trial.valid() && trial.target == trial.gates.back();
        values << std::setprecision(17)
               << (station ? (terminal ? "destination" : "station") : "direct") << ','
               << target->id() << ',' << trial.reason() << ',' << trial.alternativeResult();
        if (valid)
        {
            values << ',' << trial.costToTarget << ',' << trial.passesToTarget << ','
                   << trial.passCostToTarget << ',' << trial.route.cost() << ','
                   << trial.passesToGoal << ',' << trial.passCostToGoal << ','
                   << cost.chargeSeconds << ',' << cost.waiting << ',';
            if (station) values << cost.tariff;
            values << ',' << cost.route << ',' << cost.chargeTime << ',' << cost.waitCost
                   << ',' << cost.yen << ',' << cost.total();
        }
        else
        {
            values << std::string(14, ','); // No fabricated prices or zero service on failure.
        }
        values << ',' << trial.roadFound << ',' << trial.energyChecked
               << ',' << cost.deltaReason() << ',';
        if (cost.delta == VehicleEV::CSCost::Delta::Available) values << cost.deltaRoad;
        values << ',' << finalist;
        if (valid && trial.visit.approach)
        {
            const auto& v = trial.visit;
            values << ',' << v.approach->id() << ',' << v.arrivalMs << ',' << v.arrivalJ
                   << ',' << v.departureMs << ',' << v.departureJ << ',' << v.serviceSeconds
                   << ',' << v.wait.seconds << ',';
            if (station) values << v.wait.name();
            const auto status = v.wait.status;
            if (status == CSWaitInformation::Status::Delivered
                || status == CSWaitInformation::Status::Expired
                || status == CSWaitInformation::Status::Unavailable)
                values << ',' << v.wait.observationMs << ',' << v.wait.deliveryMs;
            else values << ",,";
        }
        else values << std::string(10, ',');
        const auto& quantity = trial.visit.quantity;
        if (valid && quantity.enabled && quantity.feasible)
            values << ',' << quantity.requestJ / charging_quantity::kWh
                   << ',' << quantity.billedKWh << ',' << quantity.pricePerKWh
                   << ',' << quantity.paymentYen << ',' << quantity.laterPaymentYen;
        else values << std::string(5, ',');
        if (paths)
        {
            values << ',';
            bool first = true;
            for (const auto* node : trial.route.intersections())
            {
                values << (first ? "" : "|") << node->id();
                first = false;
            }
        }
        rows.push_back({target, valid, cost.total(), values.str()});
    }

    std::string option(const char* name, const char* fallback)
    {
        const char* value = std::getenv(name);
        return value ? value : fallback;
    }

    void writeCounts(std::ostream& out, const Counters& work)
    {
        out << work.searches << ',' << work.trials << ',' << work.legs << ',' << work.hits
            << ',' << work.expansions << ',' << work.linkCosts;
    }

    class Driver : public AppCalc
    {
    public:
        bool replay()
        {
            const auto strategy = option("EMATES_STRATEGY", "COST");
            const auto mode = option("EMATES_CS_TRACE", "off");
            const int repeats = std::stoi(option("EMATES_REPEATS", "1"));
            const bool measure = mode != "off";
            paths = mode == "paths";
            if (repeats <= 0 || (measure && !paths && mode != "costs")) return false;
            VehicleEV::CSSearchStrategyFnPtr score;
            if (strategy == "COST") score = &VehicleEV::evalByCost;
            else if (strategy == "SUM_COST") score = &VehicleEV::evalBySumCost;
            else if (strategy == "WAITING_SUM_COST") score = &VehicleEV::evalByWaitingTimeSumCost;
            else return false;

            std::ofstream decisions, candidates;
            if (measure)
            {
                decisions.open("decisions.csv");
                candidates.open("candidates.csv");
                if (!decisions || !candidates) return false;
                decisions << "vehicle_id,decision,time_ms,from,to,position_m,remaining_via,"
                    "info_ms,strategy,generation_searches,generation_trials,generation_legs,"
                    "generation_hits,generation_expansions,generation_links,searches,trials,"
                    "legs,cache_hits,expansions,link_costs,vehicle_draws,road_draws,"
                    "selected,committed,generation_ns,selection_ns,logging_ns,peak_rss_kib,"
                    "queue_pops,reused_expansions,expansion_requests\n";
                candidates << "vehicle_id,decision,rank,selected,committed,kind,id,status,"
                    "alternative,target_cost,target_passes,target_pass_cost,goal_cost,"
                    "goal_passes,goal_pass_cost,service_s,wait_s,tariff,route_term,service_term,"
                    "wait_term,price_term,total,road_found,energy_checked,delta_status,delta_road,"
                    "finalist,approach,arrival_ms,arrival_j,departure_ms,departure_j,forecast_service_s,"
                    "forecast_wait_s,report_state,observed_ms,delivered_ms,"
                    "request_kwh,forecast_billed_kwh,price_per_kwh,payment_yen,later_payment_yen"
                    << (paths ? ",path" : "") << '\n';
            }

            // Generate the real EV and ordinary OD route once, including cold/warm cache use.
            Counters generation;
            counters = measure ? &generation : nullptr;
            const auto start = Clock::now();
            if (!_simulator->run(1200)) return false;
            const auto generationNs = elapsedNs(start);
            counters = nullptr;
            const auto& vehicles = getObjectManager().vehicles();
            if (vehicles.size() != 1) return false;
            auto* ev = dynamic_cast<VehicleEV*>(vehicles.front());
            if (!ev || !ev->location()->section()) return false;
            const auto* rear = ev->location()->prevIntersection();
            const auto* front = ev->location()->section()->anotherIntersection(rear);
            const auto now = getTimeManager().time();
            const auto& stations = _simulator->roadMap()->csNodesFast();
            if (stations.empty()) return false;
            // Fix energy and publish a nonzero waiting time for the first station at now.
            ev->addBatteryRemain(25 * charging_test::joulesPerKWh - ev->batteryRemain());
            charging_test::EV occupant;
            occupant.prepare(*stations.front(), 50, 39);
            stations.front()->addEV(&occupant);
            for (auto* station : stations) station->renewEstimatedWaitingTime();
            std::string via;
            const auto* route = ev->globalRoute();
            for (std::size_t i = route->lastPassedGateIndex() + 1; i + 1 < route->gates().size(); ++i)
            {
                if (!via.empty()) via += '|';
                via += route->gates()[i]->id();
            }
            for (int sequence = 1; sequence <= repeats; ++sequence)
            {
                rows.clear();
                Counters work;
                work.shareArrivals = option("EMATES_SHARE_ARRIVALS", "1") == "1";
                counters = measure ? &work : nullptr;
                VehicleEV::ChargingCandidates evaluated;
                const auto before = ev->randomNumberGenerator()->numCalled();
                const auto started = Clock::now();
                const auto selected = ev->selectChargingRoute(
                    score, rear, front, measure ? &evaluated : nullptr);
                const auto shortlist = charging_choice::finalists(evaluated.options, 2);
                const bool committed = ev->commitChargingRoute(selected);
                const auto duration = elapsedNs(started);
                counters = nullptr;
                const auto draws = ev->randomNumberGenerator()->numCalled() - before;
                const auto chosen = selected.target ? selected.target->id() : "";
                // Check the next sample without advancing the production stream.
                auto engine = ev->randomNumberGenerator()->engine();
                std::cout << "CHECK " << sequence << ' ' << chosen << ' ' << committed << ' '
                          << draws << ' ' << roadDraws << ' ' << engine() << '\n';
                if (!measure) continue;
                const auto writing = Clock::now();
                std::vector<bool> included(evaluated.plans.size(), false);
                for (const auto& option : shortlist) included.at(option.index) = true;
                for (std::size_t i = 0; i < included.size(); ++i)
                {
                    record(evaluated.plans[i], evaluated.costs[i], included[i]);
                }
                std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
                    return a.valid != b.valid ? a.valid : a.total < b.total;
                });
                int rank = 0;
                for (const auto& row : rows)
                {
                    const bool picked = row.target == selected.target;
                    candidates << ev->id() << ',' << sequence << ',';
                    if (row.valid) candidates << ++rank;
                    candidates << ',' << picked << ',';
                    if (picked) candidates << committed;
                    candidates << ',' << row.fields << '\n';
                }
                candidates.flush();
                const auto loggingNs = elapsedNs(writing) + work.loggingNs;
                decisions << std::setprecision(17) << ev->id() << ',' << sequence << ',' << now
                          << ',' << rear->id() << ',' << front->id() << ','
                          << ev->location()->distanceFromInflowBorder() << ',' << via << ','
                          << now << ',' << strategy << ',';
                writeCounts(decisions, generation);
                decisions << ',';
                writeCounts(decisions, work);
                decisions << ',' << draws << ',' << roadDraws << ',' << chosen << ',' << committed
                          << ',' << generationNs << ',' << duration - work.loggingNs << ','
                          << loggingNs << ',' << peakRssKiB() << ',' << work.pops << ','
                          << work.reused << ',' << work.expansions + work.reused << '\n';
            }
            stations.front()->removeEV(&occupant);
            if (measure && (!decisions.flush() || !candidates.flush())) return false;
            return true;
        }
    };
}

int main(int argc, char* argv[])
{
    cs_benchmark::Driver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    std::cout << std::setprecision(17);
    if (!app.replay())
    {
        std::cerr << "CS benchmark requires a single EV on the approach at 1200 ms\n";
        return 2;
    }
    return app.batchRun();
}

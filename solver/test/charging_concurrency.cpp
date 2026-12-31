#include "charging_fixture.hpp"
#include "../CSNodeNormal.hpp"
#include <algorithm>
#include <atomic>
#include <thread>
#include <utility>
#include <vector>

namespace
{
    using namespace charging_test;

    // Start two operations together. Only inspect live assignments after join.
    template <class First, class Second>
    void together(First first, Second second)
    {
        std::atomic<int> ready {0};
        auto meet = [&]() {
            ++ready;
            while (ready.load() != 2)
            {
                std::this_thread::yield();
            }
        };
        std::thread worker([&]() {
            meet();
            first();
        });
        meet();
        second();
        worker.join();
    }

    bool connected(CSNodeNormal& station, EV& car)
    {
        auto* charger = static_cast<ChargerNormal*>(station.charger());
        return charger->vehicles().count(&car) == 1;
    }

    bool connected(CSNodeFast& station, EV& car)
    {
        const auto ports = station.chargingVehicles();
        return std::count(ports.begin(), ports.end(), &car) == 1;
    }

    template <class Station>
    void limits(Checks& check, Station& station)
    {
        configure(station, 2, 5);
        check.expect(!station.hasAdmissionLimit() && station.capacity() == 2,
                     "waiting spaces omitted");
        check.expect(!station.setWaitingSpaces(-1) && !station.hasAdmissionLimit(),
                     "reject negative spaces");
        check.expect(station.setWaitingSpaces(0) && station.hasAdmissionLimit()
                     && station.admissionLimit() == 2, "ports only");
        check.expect(station.setWaitingSpaces(3) && station.capacity() == 2
                     && station.admissionLimit() == 5, "two ports and three waiting spaces");
    }

    template <class Station>
    void bounded(Checks& check, Station& station)
    {
        using Result = CSNodeBase::Admission;
        configure(station, 2, 5);
        station.setWaitingSpaces(3);
        EV cars[6];
        for (auto& car : cars) car.prepare(station, 50, 20);
        for (int i = 0; i < 4; ++i)
            check.expect(station.addEV(&cars[i]) == Result::Accepted, "initial admission");

        // 2台で最後の1枠を競う。 / Two EVs compete for the last place.
        Result a, b;
        together([&]() { a = station.addEV(&cars[4]); },
                 [&]() { b = station.addEV(&cars[5]); });
        EV& admitted = cars[a == Result::Accepted ? 4 : 5];
        EV& refused = cars[a == Result::Accepted ? 5 : 4];
        check.expect((a == Result::Accepted && b == Result::Full)
                     || (b == Result::Accepted && a == Result::Full), "last place");
        check.expect(!station.hasAdmissionSpace() && station.waitingVehicles().size() == 5
                     && station.waitingVehicles().back() == &admitted
                     && admitted.isWaiting() && !admitted.isChargingInCS()
                     && admitted.chargingVisits().size() == 1, "accepted once");
        check.expect(!refused.isWaiting() && !refused.isChargingInCS()
                     && !connected(station, refused) && refused.chargingVisits().empty(),
                     "refusal changed the EV");
        check.expect(station.addEV(&admitted) == Result::Invalid
                     && admitted.chargingVisits().size() == 1, "duplicate visit");

        together([&]() { station.removeEV(&cars[0]); },
                 [&]() { a = station.addEV(&refused); });
        check.expect(station.waitingVehicles().size() == (a == Result::Full ? 4u : 5u)
                     && station.hasAdmissionSpace() == (a == Result::Full),
                     "arrival concurrent with departure");
        if (a == Result::Full) a = station.addEV(&refused);
        check.expect(a == Result::Accepted && refused.chargingVisits().size() == 1
                     && station.waitingVehicles().back() == &refused
                     && connected(station, cars[1]) && connected(station, cars[2])
                     && station.servedEV() == 1, "released slot and FIFO handoff");
        for (auto& car : cars) station.removeEV(&car);
        station.setWaitingSpaces(0);
        check.expect(station.addEV(&cars[0]) == Result::Accepted
                     && station.addEV(&cars[1]) == Result::Accepted
                     && station.addEV(&cars[2]) == Result::Full, "no extra spaces");
        station.removeEV(&cars[0]);
        station.removeEV(&cars[1]);
    }

    template <class Station>
    void handoff(Checks& check, Station& station)
    {
        configure(station, 1, 5);
        EV a, b;
        a.prepare(station, 50, 20);
        b.prepare(station, 50, 20);
        EV* leaving = &a;
        EV* arriving = &b;
        station.addEV(leaving);
        for (int i = 1; i <= 32; ++i)
        {
            together([&]() { station.addEV(arriving); },
                     [&]() { station.removeEV(leaving); });
            check.expect(station.servedEV() == i, "departure count after handoff");
            check.expect(station.waitingVehicles() == std::vector<VehicleEV*>{arriving},
                         "handoff left a stale or missing queue entry");
            check.expect(!leaving->isWaiting() && !leaving->isChargingInCS()
                             && !connected(station, *leaving),
                         "departed EV still assigned");
            check.expect(arriving->isWaiting() && arriving->isChargingInCS()
                             && connected(station, *arriving),
                         "arriving EV missed the released port");
            std::swap(leaving, arriving);
        }
        station.removeEV(leaving);
        check.expect(station.waitingVehicles().empty() && station.charger(0)->isEmpty(),
                     "port not released after final departure");
    }

    template <class Station>
    void allocation(Checks& check, Station& station)
    {
        configure(station, 2, 60);
        EV a, b, c, d, e;
        for (auto* car : {&a, &b, &c, &d, &e})
        {
            car->prepare(station, 50, 20);
        }
        together([&]() { station.addEV(&a); }, [&]() { station.addEV(&a); });
        check.expect(station.waitingVehicles() == std::vector<VehicleEV*>{&a},
                     "duplicate admission");
        for (auto* car : {&b, &c, &d, &e})
        {
            station.addEV(car);
        }
        check.expect(a.isChargingInCS() && b.isChargingInCS() && !c.isChargingInCS(),
                     "initial port allocation");
        together([&]() { station.removeEV(&a); }, [&]() { station.removeEV(&b); });
        // Either physical port can be released first. FIFO order is fixed.
        check.expect(station.servedEV() == 2
                         && station.waitingVehicles() == std::vector<VehicleEV*>{&c, &d, &e},
                     "two simultaneous departures changed FIFO order");
        check.expect(connected(station, c) && connected(station, d)
                         && c.isChargingInCS() && d.isChargingInCS()
                         && e.isWaiting() && !e.isChargingInCS() && !connected(station, e),
                     "expected the two longest-waiting EVs on distinct ports");
        together([&]() { station.removeEV(&c); }, [&]() { station.removeEV(&c); });
        check.expect(station.servedEV() == 3 && !c.isChargingInCS()
                         && station.waitingVehicles() == std::vector<VehicleEV*>{&d, &e}
                         && connected(station, d) && connected(station, e),
                     "duplicate departure changed service count or allocation");
        station.addEV(&a);
        station.removeEV(&a);
        check.expect(station.servedEV() == 3 && !a.isWaiting() && !a.isChargingInCS()
                         && connected(station, d) && connected(station, e),
                     "withdrawal from the queue counted as service or displaced an EV");
        station.removeEV(&d);
        station.removeEV(&e);
    }

    template <class Station>
    void concurrentPower(Checks& check, Station& station, double ratingKW)
    {
        configure(station, 2, ratingKW);
        EV a, b;
        for (auto* car : {&a, &b})
        {
            car->prepare(station, 50, 20);
            station.addEV(car);
        }
        const long long ms = AppMates::getTimeManager().unit();
        for (int i = 1; i <= 32; ++i)
        {
            // Change the power between steps to expose a one-step lag.
            AppMates::getTimeManager().increment();
            const double kW = i % 2 ? ratingKW : ratingKW / 2;
            station.setOutPower(kW);
            station.initCharge();
            double first = 0, second = 0;
            together([&]() { first = a.chargeStepJ(); },
                     [&]() { second = b.chargeStepJ(); });
            check.near(first, kW * ms, "first EV gain (J)");
            check.near(second, kW * ms, "second EV gain (J)");
            check.near(station.instantaneousCharge(), first + second, "station step total (J)");
            check.expect(station.occupancy() == 2LL * i * ms, "occupied port time (ms)");
        }
        station.removeEV(&a);
        station.removeEV(&b);
    }

    void concurrentRouting(Checks& check)
    {
        FastPorts ports;
        ports.fill();
        auto& station = ports.station;
        EV requester;
        requester.prepare(station, 50, 31);
        requester.setRoutingParams({0, 1, 0, 0, 0, 1, 0, 1});
        station.renewEstimatedWaitingTime();
        check.near(station.estimatedWaitingTime(), 60, "initial wait (s)");
        const int iterations = 100000;
        int mismatches = 0;
        together(
            [&]() {
                // Deliver 0.5 kWh to the incumbent with 1 kWh remaining.
                for (int i = 0; i < iterations; ++i)
                {
                    ports.second.addBatteryRemain(18.0);
                    if (i % 1024 == 0)
                    {
                        std::this_thread::yield();
                    }
                }
            },
            [&]() {
                for (int i = 0; i < iterations; ++i)
                {
                    const auto cost = requester.cost(
                        17, station, EV::CostStrategy::WAITING_SUM_COST);
                    if (cost.chargeSeconds != 540 || cost.waiting != 60 || cost.total() != 617)
                    {
                        ++mismatches;
                    }
                }
            });
        check.expect(mismatches == 0, "routing observed an in-progress update");
        check.near(ports.first.batteryRemain(), 31 * joulesPerKWh, "other port energy (J)");
        check.near(ports.second.batteryRemain(), 39.5 * joulesPerKWh, "updated energy (J)");
        check.near(requester.batteryRemain(), 31 * joulesPerKWh, "requester energy (J)");
        check.near(station.estimatedWaitingTime(), 60, "wait changed before refresh");
        station.renewEstimatedWaitingTime();
        check.near(station.estimatedWaitingTime(), 30, "refreshed wait (s)");
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    CSNodeNormal normalLimit("000003", "11", nullptr);
    CSNodeFast fastLimit("000019", "1111", nullptr);
    limits(check, normalLimit);
    limits(check, fastLimit);
    CSNodeNormal normalBounded("000003", "11", nullptr);
    CSNodeFast fastBounded("000019", "1111", nullptr);
    bounded(check, normalBounded);
    bounded(check, fastBounded);
    CSNodeNormal normal("000003", "11", nullptr);
    CSNodeFast fast("000019", "1111", nullptr);
    handoff(check, normal);
    handoff(check, fast);
    CSNodeNormal normalQueue("000003", "11", nullptr);
    CSNodeFast fastQueue("000019", "1111", nullptr);
    allocation(check, normalQueue);
    allocation(check, fastQueue);
    CSNodeNormal normalDelivery("000003", "11", nullptr);
    CSNodeFast fastDelivery("000019", "1111", nullptr);
    concurrentPower(check, normalDelivery, 5);
    concurrentPower(check, fastDelivery, 60);
    concurrentRouting(check);
    return check.failures == 0 ? 0 : 1;
}

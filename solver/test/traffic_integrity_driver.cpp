// Observe completed ticks in the regression binary only.
#include "../AppCalc.hpp"
#include "../io/VehicleTripWriter.hpp"
#include "../GVManager.hpp"
#include "../Lane.hpp"
#include "../ObjectManager.hpp"
#include "../Section.hpp"
#include "../Simulator.hpp"
#include "../TimeManager.hpp"
#include "../Vehicle.hpp"
#include "../VehicleDeterminer.hpp"
#include "../VehicleLaneChangeDeterminer.hpp"
#include "../VirtualLeader.hpp"
#include "../RoadMap.hpp"
#include "../TrafficCounterComponent.hpp"
#include "../VehicleEV.hpp"
#include "../VehicleEVBodyProperty.hpp"
#include "../VehicleEVEnergy.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <string>

// Probe the actual car's parameters without modifying its state. Keep
// contact cases reproducible even when traffic no longer produces them.
static bool checkFollowing(const Vehicle* car, const Vehicle* other)
{
    const auto* d = car->determiner();
    const auto* body = car->body();
    const double brake = body->maxDeceleration();
    const double h = car->scene()->desiredHeadway();
    const double v = car->velocity();
    for (double dv : {0., v})
    {
        const double s = d->calcSafetyDistance(v, dv, h);
        for (double gap : {-4., 0., 1e-300, 1e-8, 30.})
        {
            const double actual = d->calcAcceleration(gap, dv, h);
            const double predicted = d->calcAcceleration(gap, s);
            if (!std::isfinite(actual) || !std::isfinite(predicted)
                || actual < brake || actual > body->maxAcceleration()
                || (gap <= 0 && (actual != brake || predicted != brake)))
                return false;
            if (gap == 30.)
            {
                const double free = 1 - std::pow(v / car->scene()->vMax(), 4);
                const double ratio = std::pow(s / gap, 2);
                if (std::abs(actual - std::max(brake,
                        body->maxAcceleration() * std::min(free, 1 - ratio))) > 1e-15
                    || std::abs(predicted - body->maxAcceleration() * (free - ratio)) > 1e-15)
                    return false;
            }
        }
    }
    const auto* lc = other->laneChangeDeterminer();
    return !lc->isGapAcceptable(0, other, car)
        && !lc->isGapAcceptable(-4, other, car)
        && (v > 0 || lc->isGapAcceptable(3, other, car));
}

class TrafficDriver : public AppCalc
{
public:
    // One prescribed tick, using a single pre-action snapshot for a platoon.
    bool emergency(const std::string& mode)
    {
        auto& clock = getTimeManager();
        const bool cross = mode == "boundary";
        const bool reverse = mode == "reverse";
        while (clock.time() < 15000)
        {
            if (!_simulator->run(clock.time() + clock.unit())) return false;
            auto cars = getObjectManager().vehicles();
            if (cars.size() != 3) continue;
            std::sort(cars.begin(), cars.end(),
                      [](Vehicle* a, Vehicle* b) { return a->id() < b->id(); });
            auto* lane = const_cast<Lane*>(cars[0]->location()->lane());
            if (!cars[0]->location()->section() || !cars[0]->location()->nextLane())
                return false;
            const double dx = cars[0]->bodyLength() + .5;
            const double x = cross ? lane->length() - .25 : 60.;
            const double lead = mode == "moving" ? .002 : 0.;
            const double dt = clock.unit();
            clock.increment();
            _simulator->roadMap()->renewRetainedAgentInformation();
            TrafficCounterComponent before(nullptr), beyond(nullptr);
            before.setPosition(lane, x + .1);
            lane->addTrafficCounter(x + .1, &before);
            auto* next = cross ? const_cast<Lane*>(cars[0]->location()->nextLane()) : lane;
            const double far = cross ? .35 : x + .75;
            beyond.setPosition(next, far);
            next->addTrafficCounter(far, &beyond);
            double trip[3];
            for (int i = 0; i < 3; ++i)
            {
                auto* car = cars[i];
                auto* loc = const_cast<VehicleLocation*>(car->location());
                if (loc->lane() != lane) return false;
                loc->setDistance(x - i * dx);
                trip[i] = loc->tripLength();
                auto* scene = const_cast<VehicleScene*>(car->scene());
                scene->clear();
                const bool following = i || cross;
                if (following)
                    scene->addLeader(new VirtualLeader(
                        .5, i > 1 ? .01 : lead, VirtualLeader::VEHICLE_FRONT));
                const_cast<VehicleBehavior*>(car->behavior())->setVelocity(
                    following ? .01 : lead);
                const_cast<VehicleDecision*>(car->decision())->setDecidedAccel(
                    following ? -5e-6 : 0.);
            }
            for (int j = 0; j < 3; ++j) cars[reverse ? 2-j : j]->act();
            for (int i = 0; i < 3; ++i)
            {
                auto* car = cars[i];
                car->postact();
                const auto* loc = car->location();
                const bool following = i || cross;
                const double gain = following ? .5 : lead * dt;
                const double a = following ? (gain / dt - .01) / dt : 0.;
                const double pos = cross && !i ? .25 : x - i * dx + gain;
                if (loc->lane() != (i ? lane : next)
                    || std::abs(loc->distance() - pos) > 1e-8
                    || std::abs(loc->tripLength() - trip[i] - gain) > 1e-8
                    || std::abs(car->velocity() * dt - gain) > 1e-8
                    || std::abs(car->accel() - a) > 1e-12
                    || car->actor()->clearanceStops() != unsigned(following))
                    return false;
                if (auto* ev = dynamic_cast<VehicleEV*>(car))
                {
                    const auto& body = *static_cast<const VehicleEVBodyProperty*>(ev->body());
                    const double work = ev_energy::wheelWork(
                        body, gain / dt, a, loc->lane()->gradient(), dt).totalJ();
                    if (std::abs(ev->stepEnergy().drive.wheelJ - work) > 1e-6) return false;
                }
            }
            // This injected step bypasses the simulator's normal output barrier.
            if (getGVManager().getFlag("FLAG_OUTPUT_MOTION_DIAGNOSTICS"))
                VehicleTripWriter::writeMotionDiagnostics();
            return before.records().size() == unsigned(cross || lead > 0)
                && beyond.records().empty();
        }
        return false;
    }

    int observe()
    {
        auto& clock = getTimeManager();
        const auto end = getGVManager().getMaxTime();
        std::ofstream out("motion.csv");
        out << std::setprecision(15);
        out << "ms,id,road,lane,x,length,room,speed,accel,front,changing,leader,limits,contacts,px,py,dx,dy,width,brake_limit_mps2,bound,merge_preview\n";
        const char* merge = std::getenv("EMATES_TEST_MERGE");
        const bool approach = std::getenv("EMATES_TEST_APPROACH") != nullptr;
        const char* stop = std::getenv("EMATES_TEST_HOLD");
        bool hold = merge && stop && *stop == '1';
        const char* pair = std::getenv("EMATES_TEST_YELLOW_PAIR");
        const char* turnGap = std::getenv("EMATES_TEST_TURN_GAP_M");
        const char* turnRoom = std::getenv("EMATES_TEST_TURN_ROOM_M");
        const char* turnSpeed = std::getenv("EMATES_TEST_TURN_SPEED_MPS");
        const char* sleeping = std::getenv("EMATES_TEST_CONFLICT_SLEEP");
        if (pair)
        {
            const int dt = std::atoi(pair);
            if (dt != 50 && dt != 100 && dt != 200) return 4;
            clock.setUnit(dt);
        }
        // Leave the last tick to the regular batch finalizer.
        while (clock.time() + clock.unit() < end)
        {
            if (!_simulator->run(clock.time() + clock.unit())) return 2;
            const auto& cars = getObjectManager().vehicles();
            // 右折車と対向直進車を実レーンに配置し、以降は通常走行。
            // Initialize a right turn and an opposing through car
            // on their actual approaches, then use normal motion.
            if (turnGap && clock.time() == 36000)
            {
                if (!turnRoom || !turnSpeed || cars.size() != 2) return 4;
                for (const auto* car : cars)
                {
                    auto* loc = const_cast<VehicleLocation*>(car->location());
                    const auto* road = loc->section();
                    if (!road) return 4;
                    const bool turning = road->id() == "000000000001";
                    const double room = std::atof(turning ? turnRoom : turnGap);
                    const double remaining = road->distanceToNext(loc->lane(), loc->distance());
                    const double x = loc->distance() + remaining - room - car->bodyLength() / 2;
                    if (x < 0 || x > loc->lane()->length()) return 4;
                    loc->setDistance(x);
                    const_cast<VehicleBehavior*>(car->behavior())->setVelocity(
                        turning ? std::atof(turnSpeed) / 1000.
                                : (std::getenv("EMATES_TEST_STOPPED_THROUGH") ? 0. : .0222));
                }
            }
            // 停止線付近での休止と、右折車の接近を同時に再現。
            // Set the front at the line or just inside, then allow a normal restart.
            if (sleeping && clock.time() == 14000)
            {
                const bool queue = std::getenv("EMATES_TEST_BLOCKED_EXIT") != nullptr;
                if (cars.size() != (queue ? 3u : 2u)) return 4;
                for (const auto* car : cars)
                {
                    auto* loc = const_cast<VehicleLocation*>(car->location());
                    auto* state = const_cast<VehicleBehavior*>(car->behavior());
                    // 対向車の出口だけを一時的に塞ぐ。譲りの判定は通常通り。
                    // Hold the queue tail on the opposing exit, not the opponent.
                    const bool tail = queue && car->id() == "000000";
                    if (tail && (!loc->section() || loc->section()->id() != "000000000001"))
                        return 4;
                    const bool turning = !tail && car->directionFrom() == 0;
                    const double room = turning ? (queue ? 2. : 70.) : std::atof(sleeping);
                    if (tail) loc->setDistance(car->bodyLength() / 2 + 3.);
                    else loc->setDistance(loc->lane()->length() - room - car->bodyLength() / 2);
                    state->setVelocity(turning && !queue ? .02055 : 0.);
                    state->setAccel(0);
                    const_cast<VehicleDecision*>(car->decision())->setDecidedAccel(0);
                    if (tail) state->setSleepDuration(20000);
                    else if (!turning && !queue) state->setSleepDuration(1500);
                }
            }
            // 黄開始400 ms前に追従車列の初期状態だけを揃える。
            // Set up a following pair 400 ms before yellow, then run freely.
            if (pair && clock.time() + clock.unit() == 8000)
            {
                if (cars.size() != 2
                    || cars[0]->location()->lane() != cars[1]->location()->lane()) return 4;
                for (int i = 0; i < 2; ++i)
                {
                    const auto* car = cars[i];
                    auto* loc = const_cast<VehicleLocation*>(car->location());
                    const double room = i ? 60.85 : 19.6;
                    loc->setDistance(loc->lane()->length() - room - car->bodyLength() / 2);
                    auto* state = const_cast<VehicleBehavior*>(car->behavior());
                    state->setVelocity(i ? .0222 : .0195);
                }
            }
            // 同じ出口へ向かう実際のコネクタ上で、合流のタイミングのみを揃える。
            // Align arrivals on real connectors, then let the solver resolve the merge.
            if (merge && (clock.time() == 8000 || clock.time() == 8100))
            {
                if (cars.size() < 2) return 3;
                for (const auto* car : cars)
                {
                    auto* loc = const_cast<VehicleLocation*>(car->location());
                    auto* behavior = const_cast<VehicleBehavior*>(car->behavior());
                    const bool approaching = clock.time() == 8000;
                    if (approaching != bool(loc->section())) return 3;
                    const double room = approaching ? .25
                        : (car->directionFrom() == 0 ? 5.5 : 5.5 + std::atof(merge));
                    if (loc->lane()->length() < room) return 3;
                    loc->setDistance(loc->lane()->length() - room);
                    behavior->setVelocity(.01);
                }
            }
            // 両車とも単路上。以降の速度・進入時刻はソルバーに任せる。
            // Set both approaches once. Do not reposition either car in the junction.
            if (approach && clock.time() == 8000)
            {
                if (cars.size() != 2) return 3;
                for (const auto* car : cars)
                {
                    auto* loc = const_cast<VehicleLocation*>(car->location());
                    if (!loc->section()) return 3;
                    const bool through = car->directionFrom() == 0;
                    loc->setDistance(loc->lane()->length() - (through ? .25 : 2.));
                    const_cast<VehicleBehavior*>(car->behavior())->setVelocity(
                        through ? .008 : .006);
                }
            }
            for (const auto* car : cars)
            {
                const auto* loc = car->location();
                // Stop the first vehicle just downstream with its rear still in the junction.
                if (hold && clock.time() > 8100 && loc->section())
                {
                    auto* behavior = const_cast<VehicleBehavior*>(car->behavior());
                    behavior->setVelocity(0);
                    behavior->setSleepDuration(1000);
                    const_cast<VehicleDecision*>(car->decision())->setDecidedAccel(0);
                    hold = false;
                }
                const auto* lane = loc->lane();
                if (!lane) continue;
                if (loc->section() && cars.size() == 2 && car->scene()->vMax() > 0
                    && !checkFollowing(car, car == cars[0] ? cars[1] : cars[0]))
                {
                    std::cerr << "following check failed at " << clock.time()
                              << " ms for " << car->id() << std::endl;
                    return 2;
                }
                // Keep the intervening junction ticks, including the last one before a split.
                out << clock.time() << ',' << car->id() << ',' << lane->parent()->id()
                    << ',' << lane->id() << ',' << loc->distance() << ','
                    << car->bodyLength() << ',' << lane->length() - loc->distance()
                    << ',' << car->velocity() * 1000 << ',' << car->accel() * 1e6 << ',';
                std::string front;
                for (const auto* leader : car->scene()->leaders())
                {
                    if (leader->vlType() == VirtualLeader::VEHICLE_FRONT)
                    {
                        out << leader->distance();
                        front = leader->annotation();
                        break;
                    }
                }
                // 移動上限と一致した制約を列挙。制限の発動は limits の差分で判定。
                // Report all matching bounds. Only a rise in limits means clipping.
                std::string bound;
                bool preview = false;
                for (const auto* leader : car->scene()->leaders())
                {
                    const auto& note = leader->annotation();
                    preview |= note.compare(0, 13, "MergePreview:") == 0;
                    if (std::abs(leader->distance() - car->scene()->frontClearance()) > 1e-8)
                        continue;
                    if (!bound.empty()) bound += "|";
                    bound += note.compare(0, 6, "Merge:") == 0
                        ? note : leader->vlTypeString();
                }
                out << ',' << (car->decision()->isLaneChangeActive()
                               || std::abs(loc->error()) > 1e-7) << ',' << front
                    << ',' << car->actor()->clearanceStops()
                    << ',' << car->determiner()->nonpositiveGaps()
                    << ',' << loc->position().x() << ',' << loc->position().y()
                    << ',' << car->directionVector().x() << ',' << car->directionVector().y()
                    << ',' << car->bodyWidth() << ',' << -car->body()->maxDeceleration() * 1e6
                    << ',' << bound << ',' << preview << '\n';
            }
        }
        out.close();
        return out ? batchRun() : 2;
    }
};

int main(int argc, char** argv)
{
    TrafficDriver app;
    app.initialize(argc, argv, 1);
    app.getReadySimulator();
    if (const char* mode = std::getenv("EMATES_TEST_BRAKE"))
        return app.emergency(mode) ? 0 : 3;
    return std::getenv("EMATES_TEST_OBSERVE") ? app.observe() : app.batchRun();
}

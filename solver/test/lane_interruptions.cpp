#include "charging_fixture.hpp"
#include "../LaneInSection.hpp"
#include "../LaneInIntersection.hpp"
#include "../Section.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace
{
    struct Car : Vehicle
    {
        Car(const char* id, Section& road, Lane& lane, double position)
        {
            setId(id);
            _location.setSection(&road);
            _location.setLane(&lane);
            _location.setDistance(position);
            _body->setBodyLength(4);
            _behavior.setVelocity(0.01); // 36 km/h
        }

        void request(Lane& target, double distanceTo, double utility)
        {
            _decision.setIsLaneChangeRequired(true);
            _behavior.setLaneTo(&target);
            _behavior.setDistanceTo(distanceTo);
            _localRoute.setTargetUtility(utility);
        }

        void setMotion(double speed, double limit, double brake = -4e-6)
        {
            _body->setMaxAcceleration(2e-6); // m/ms²
            _body->setMaxDeceleration(brake);
            _body->setJamDistance(2.);
            _behavior.setVelocity(speed);
            _scene.setVMax(limit);
            _scene.setDesiredHeadway(1000.);
        }

        void prepareFollowing(bool shift)
        {
            _body->setMaxAcceleration(3.e-6);
            _body->setMaxDeceleration(-5.e-6);
            _body->setJamDistance(2.);
            _scene.setVMax(.020);
            _decision.setIsLaneChangeRequired(shift);
            _localRoute.setTargetDirection(LanePosition::Left);
            _localRoute.setTargetUtility(1.);
            observe();
        }

        double follow(double speed, double gap, double frontSpeed,
                      VirtualLeader::VLType type = VirtualLeader::VEHICLE_FRONT)
        {
            _scene.clear();
            _behavior.setVelocity(speed);
            _scene.addLeader(new VirtualLeader(gap, frontSpeed, type));
            _determiner.determine();
            _scene.clear();
            return _decision.decidedAccel();
        }

        bool judge(const Vehicle& leader, double gap, double utility)
        {
            _localRoute.setTargetUtility(utility);
            _decision.setIsLaneChangeRequired(true);
            _decision.setIsLaneChangeExecutable(false);
            _scene.setDesiredLaneTo(_location.lane());
            _scene.setDesiredDistanceTo(_location.distance());
            _scene.setAdjLeader(&leader, gap);
            _scene.setAdjFollower(nullptr);
            _lcDeterminer.determine();
            return _decision.isLaneChangeExecutable();
        }

        void tryShift(Lane& target, LanePosition::Type side, double sourceRoom,
                      double targetRoom, const Vehicle* blocker = nullptr)
        {
            _body->setMaxAcceleration(0);
            _decision.setDecidedAccel(0);
            _decision.setIsLaneChangeRequired(true);
            _localRoute.setTargetDirection(side);
            _location.setDistance(_location.lane()->length() - sourceRoom);
            _scene.setDesiredLaneTo(&target);
            _scene.setDesiredDistanceTo(target.length() - targetRoom);
            _scene.setAdjLeader(blocker, -1.);
            _scene.setAdjFollower(nullptr);
            _lcDeterminer.determine();
            _lcActor.act();
        }

        void sleepingTick()
        {
            _behavior.setSleepDuration(100);
            preperceive();
            perceive(); // No fresh projection or neighbor observations.
            determine();
            _lcActor.act();
            _behavior.setSleepDuration(0);
        }

        void requestSleep(double accel)
        {
            _scene.clear();
            _decision.setShouldSleep(true);
            _decision.setDecidedAccel(accel);
            act();
        }

        void advanceShift()
        {
            _lcDeterminer.determine();
            _lcActor.act();
        }

        void observe(bool reset = true)
        {
            _scene.clear();
            if (reset) _scene.setDesiredHeadway(1400);
            _lcPerceiver.perceive();
        }
    };

    // 現車線の前車が 72 km/h から最大制動。上限による移動量の切り詰め前に検査。
    // The physical leader brakes from 72 km/h. Check the requested motion
    // before the actor could clip a step to the remaining bumper gap.
    void checkQueueBraking(charging_test::Checks& check, Section& road)
    {
        using namespace amu::geometry;
        Connector a(30, AmuPoint(0, 0, 0)), b(31, AmuPoint(200, 0, 0));
        Connector c(32, AmuPoint(0, 3, 0)), d(33, AmuPoint(200, 3, 0));
        LaneInSection lane("00003031", &a, &b, new AmuLineSegment(a.point(), b.point()), &road);
        LaneInSection side("00003233", &c, &d, new AmuLineSegment(c.point(), d.point()), &road);
        lane.addSideLane({0, 200}, &side, LanePosition::Left);
        // 隣接車線の後方探索は、直結する上流車線がなければここで止まる。
        // Looking back from the adjacent lane must stop at its unconnected end.
        for (auto* link : {&lane, &side})
        {
            check.expect(!link->previousStraightLane() && !link->nextStraightLane(),
                         "an isolated lane starts without longitudinal links");
        }
        enum State { Normal, OwnRequest, FarRequest, Recovering };
        for (auto state : {Normal, OwnRequest, FarRequest, Recovering})
        {
            Car subject("000030", road, lane, 70), requester("000031", road, side, 160);
            if (state == FarRequest || state == Recovering)
            {
                requester.request(lane, 160, 1.);
                road.addWatchedVehicle(&requester);
            }
            subject.prepareFollowing(state == OwnRequest);
            road.eraseWatchedVehicle(&requester);
            if (state == Recovering) subject.observe(false);
            const double headway = subject.scene()->desiredHeadway();
            check.near(headway, state == Normal ? 1400. : state == Recovering ? 703.5 : 700.,
                       "observed headway before braking");

            // 等速・離反と隣接車線の同期では従来の時隔を保つ。
            // Keep the relaxed target at equal or opening speeds and for synchronization.
            auto unchanged = [&](double speed, double gap, double ahead, VirtualLeader::VLType type) {
                const double actual = subject.follow(speed, gap, ahead, type);
                const double wanted = subject.determiner()->calcAcceleration(gap, speed - ahead, headway);
                check.near(actual * 1e6, wanted * 1e6, "unchanged following candidate");
            };
            unchanged(.01, 10, .01, VirtualLeader::VEHICLE_FRONT);
            unchanged(.01, 10, .011, VirtualLeader::VEHICLE_FRONT);
            unchanged(.01, 11, .008, VirtualLeader::LC_ADJ_SYNC);
            // 速度差 1 m/s で 200 ms、4 m/s では通常の車頭時間が上限。
            // Restore 200 ms at 1 m/s closing speed, capped at nominal for 4 m/s.
            for (double closing : {.001, .004})
            {
                const double target = std::min(1400., headway + closing / 5.e-6);
                const double gap = closing == .001 ? 13. : 23.;
                const double actual = subject.follow(.012, gap, .012 - closing);
                const double wanted = subject.determiner()->calcAcceleration(gap, closing, target);
                check.near(actual * 1e6, wanted * 1e6, "closing on physical leader");
            }

            const double dt = AppMates::getTimeManager().unit();
            double v = .020, u = .020, gap = 32.;
            for (int i = 0; i < 150 && v > 1.e-6; ++i)
            {
                const double acceleration = subject.follow(v, gap, u);
                v = std::max(0., v + acceleration * dt);
                u = std::max(0., u - 5.e-6 * dt);
                if (v * dt > gap) break;
                gap += (u - v) * dt;
            }
            check.expect(v <= 1.e-6 && gap > 1. && gap < 3., "brake to rest without clipping");
            check.near(subject.scene()->desiredHeadway(), headway, "preserve lane-change headway");
        }
    }

    void checkGapPolicy(charging_test::Checks& check, Section& road, Lane& lane)
    {
        Car subject("000010", road, lane, 80), other("000011", road, lane, 120);
        const auto* d = subject.determiner();
        const auto* lc = subject.laneChangeDeterminer();
        // Compare both models on exactly the same state. Normalize by a_max
        // before comparing since internal accelerations are in m/ms².
        struct Example
        {
            double speedRatio, spacingRatio, following, prediction;
        };
        const Example cases[] = {
            {0., .5, .75, .75}, {.5, .5, .75, .6875}, {.8, .8, .36, -.0496},
            {1., 1., 0., -1.}, {1.2, .5, -1.0736, -1.3236}, {.8, 2., -2., -3.4096}
        };
        for (const auto& c : cases)
        {
            const double v = .01 * c.speedRatio;
            subject.setMotion(v, .01);
            other.setMotion(v, .01);
            const double s = 2. + 1000. * v;
            const double gap = s / c.spacingRatio;
            check.near(d->calcAcceleration(gap, 0., 1000.) / 2e-6,
                       c.following, "bounded following candidate");
            const double predicted = d->predictLaneChangeAcceleration(gap, s);
            check.near(predicted / 2e-6, c.prediction, "unclipped gap prediction");
            check.expect(d->calcAcceleration(gap, s) == predicted, "legacy gap prediction");
        }

        // The same 0.8/0.8 example crosses the acceptance threshold at
        // utility 0.0248. Test the actual decision, not only the formula.
        subject.setMotion(.01, .0125);
        other.setMotion(.01, .0125);
        check.expect(!subject.judge(other, 15., .02), "reject below utility threshold");
        check.expect(subject.judge(other, 15., .03), "accept above utility threshold");

        // Equal speeds at the limit, s* = 12 m, threshold = -2 m/s².
        subject.setMotion(.01, .01);
        other.setMotion(.01, .01);
        check.expect(!subject.judge(other, 11.99, .5), "reject just below critical gap");
        check.expect(subject.judge(other, 12., .5), "accept exact threshold");
        check.expect(subject.judge(other, 12.01, .5), "accept just above critical gap");
        check.expect(!subject.judge(other, .01, 1.), "full utility cannot hide excess braking");
        // The rear vehicle supplies the braking limit, the subject the utility.
        other.setMotion(.01, .01, -2e-6);
        subject.request(lane, 80., .6);
        check.expect(!lc->isGapAcceptable(12., &subject, &other), "rear braking limit");
        other.setMotion(.01, .01);
        check.expect(lc->isGapAcceptable(12., &subject, &other), "stronger rear brake");

        // 先行車が離れつつあると、予測車間がほぼ0でも加速度条件を満たす。
        // A receding leader can make the predicted gap nearly zero. At 10 m/s
        // and 4 m/s², one 100 ms braking step still needs 0.96 m of travel.
        other.setMotion(.0167, .02);
        check.expect(!subject.judge(other, .2, 1.), "front gap below one braking step");
        check.expect(!subject.judge(other, .959, 1.), "short braking step");
        check.expect(subject.judge(other, .961, 1.), "sufficient braking step");
        other.setMotion(.01, .01);
        subject.setMotion(.0167, .02);
        check.expect(!lc->isGapAcceptable(.2, &subject, &other), "rear gap below one braking step");
        check.expect(lc->isGapAcceptable(.961, &subject, &other), "receding front at rear");
        subject.setMotion(.01, .01);

        other.setMotion(.03, .03);
        check.expect(!lc->isGapAcceptable(100., &other, &subject), "negative desired gap");
        other.setMotion(0., .01);
        for (double g : {-1., 0., 1e-13, 1e-12})
            check.expect(!lc->isGapAcceptable(g, &subject, &other), "contact before courtesy");
        check.expect(lc->isGapAcceptable(1e-11, &subject, &other), "stopped rear courtesy");
        subject.setMotion(0., .01);
        check.expect(!lc->isGapAcceptable(.01, &other, &subject), "no courtesy for subject");
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    auto& gv = app.getGVManager();
    const auto& lc = gv.laneChange();
    check.near(lc.urgency(300, 10, 1), 1 - 30. / 67, "default route incentive");
    gv.resetNumeric("LMRS_TIME_S", 43.);
    check.near(lc.urgency(300, 10, 1), 1 - 30. / 43, "custom time [s]");
    check.near(lc.urgency(150, 0, 1), .5, "stationary vehicle uses distance");
    check.near(lc.urgency(150, 0, 2), .75, "two required changes");
    check.near(lc.urgency(150, 0, 0), 0., "no required change");
    gv.resetNumeric("LMRS_TIME_S", 67.);
    gv.resetNumeric("LMRS_DISTANCE_M", 150.);
    check.near(lc.urgency(150, 0, 1), 0., "custom distance [m]");
    gv.resetNumeric("LMRS_DISTANCE_M", 300.);
    using namespace amu::geometry;
    Intersection a("000001", "11", nullptr), b("000002", "11", nullptr);
    a.setRDTable(nullptr);
    b.setRDTable(nullptr);
    a.setNext(&b);
    b.setNext(&a);
    Section road("000001000002", &a, &b, nullptr);
    Connector from(0, AmuPoint(0, 0, 0)), to(1, AmuPoint(200, 0, 0));
    LaneInSection lane("00000101", &from, &to,
                       new AmuLineSegment(from.point(), to.point()), &road);
    checkGapPolicy(check, road, lane);
    checkQueueBraking(check, road);
    // 割り込み後に本人の希望値へ戻る。既存の乱数列を進めない。
    // Recover the driver's own target after a cut-in. Keep existing RNG streams.
    app.getGVManager().resetNumeric("DRIVER_HEADWAY_SPREAD_S", .14);
    app.getGVManager().resetNumeric("DRIVER_START_DELAY_MAX_S", .3);
    {
        Connector x(20, AmuPoint(0, 3, 0)), y(21, AmuPoint(200, 3, 0));
        LaneInSection side("00002021", &x, &y, new AmuLineSegment(x.point(), y.point()), &road);
        Car car("000021", road, lane, 100), front("000022", road, side, 110);
        const double normal = car.scene()->desiredHeadway();
        check.expect(normal >= 1260. && normal <= 1540.
                     && normal != front.scene()->desiredHeadway(), "distinct fixed headways");
        check.expect(car.randomNumberGenerator()->numCalled() == 0
                     && front.randomNumberGenerator()->seed() == car.randomNumberGenerator()->seed() + 1,
                     "no new seed or vehicle draw");
        front.request(lane, 110, .5);
        road.addWatchedVehicle(&front);
        car.observe(false);
        const double reduced = (normal + 700.) / 2;
        check.near(car.scene()->desiredHeadway(), reduced, "individual cut-in headway");
        road.eraseWatchedVehicle(&front);
        car.observe(false);
        check.near(car.scene()->desiredHeadway(), reduced + (normal - reduced) * .005,
                   "relax to individual headway");
    }
    app.getGVManager().resetNumeric("DRIVER_HEADWAY_SPREAD_S", 0.);
    app.getGVManager().resetNumeric("DRIVER_START_DELAY_MAX_S", 0.);
    Car subject("000000", road, lane, 100);
    for (double shift : {0., 20.})
    {
        // Same world positions, with and without an offset in lane origins.
        Connector start(2, AmuPoint(shift, 3, 0)), end(3, AmuPoint(200, 3, 0));
        LaneInSection side("00000202", &start, &end,
                           new AmuLineSegment(start.point(), end.point()), &road);
        Car front("000001", road, side, 110 - shift);
        Car rear("000002", road, side, 90 - shift);
        Car farFront("000003", road, side, 130 - shift);
        Car farRear("000004", road, side, 70 - shift);
        // In the shifted case the previous target position is stale.
        front.request(lane, 110 - shift, 0.5);
        rear.request(lane, 90 - shift, 0.5);
        farFront.request(lane, 130 - shift, 0.25);
        farRear.request(lane, 70 - shift, 0.25);
        Car* cars[] = {&front, &rear, &farFront, &farRear};
        std::array<int, 4> order = {{0, 1, 2, 3}};
        do
        {
            for (int i : order) road.addWatchedVehicle(cars[i]);
            subject.observe();
            const auto& scene = *subject.scene();
            check.expect(scene.interruptingLeader() == &front, "nearest ahead");
            check.expect(scene.interruptingFollower() == &rear, "nearest behind");
            check.near(scene.interruptingLeaderDiff(), 6, "front gap [m]");
            check.near(scene.interruptingFollowerDiff(), 6, "rear gap [m]");
            check.near(scene.desiredHeadway(), 1050, "desired headway [ms]");
            for (auto* car : cars) road.eraseWatchedVehicle(car);
        }
        while (std::next_permutation(order.begin(), order.end()));

        // Equal longitudinal offsets on opposite sides use the vehicle ID.
        Connector leftStart(4, AmuPoint(0, -3, 0)), leftEnd(5, AmuPoint(200, -3, 0));
        LaneInSection other("00000303", &leftStart, &leftEnd,
                            new AmuLineSegment(leftStart.point(), leftEnd.point()), &road);
        Car tied("000005", road, other, 110);
        tied.request(lane, 110, 0.25);
        for (bool reverse : {false, true})
        {
            road.addWatchedVehicle(reverse ? &front : &tied);
            road.addWatchedVehicle(reverse ? &tied : &front);
            subject.observe();
            check.expect(subject.scene()->interruptingLeader() == &front, "same offset");
            road.eraseWatchedVehicle(&front);
            road.eraseWatchedVehicle(&tied);
        }
    }
    subject.observe();
    check.expect(!subject.scene()->interruptingLeader()
                 && !subject.scene()->interruptingFollower(), "empty watch list");
    // A gap opens after the last safe start. Recheck both lanes, using
    // six lateral ticks of 0.5 m and five forward ticks of 1 m each.
    app.getGVManager().resetFlag("FLAG_DYNAMIC_LANE_LOOKAHEAD", true);
    app.getGVManager().resetNumeric("ERROR_VELOCITY", 18.);
    road.setLaneWidth(3.);
    Connector s(6, AmuPoint(0, 3, 0)), t(7, AmuPoint(200, 3, 0));
    LaneInSection target("00000404", &s, &t, new AmuLineSegment(s.point(), t.point()), &road);
    LaneInIntersection exit("00000005", &to, &t, new AmuLineSegment(to.point(), t.point()), &b);
    lane.addNextLane(&exit);
    target.addNextLane(&exit);
    Car stopped("000007", road, lane, 192);
    Car starting("000010", road, lane, 160);
    stopped.setMotion(0., .02);
    starting.setMotion(0., .02);
    stopped.requestSleep(0.);
    starting.requestSleep(2.e-6);
    check.expect(!stopped.decision()->shouldSleep()
                     && stopped.behavior()->sleepDuration() == 1500,
                 "retain sleep at rest");
    check.expect(!starting.decision()->shouldSleep()
                     && starting.behavior()->sleepDuration() == 0,
                 "cancel sleep after launch");

    // A blocked request survives a skipped perception tick, not its gap.
    for (double speed : {0., .005})
    {
        Car paused("000008", road, lane, 192);
        Car blocker("000009", road, target, 195);
        paused.setMotion(speed, .02);
        paused.tryShift(target, LanePosition::Left, 8, 8, &blocker);
        paused.sleepingTick();
        check.expect(paused.location()->lane() == &lane
                         && paused.decision()->isLaneChangeRequired()
                         && !paused.decision()->isLaneChangeExecutable()
                         && !paused.scene()->desiredLaneTo(),
                     "missing observation cannot open a blocked gap");
        paused.tryShift(target, LanePosition::Left, 8, 8, &blocker);
        check.expect(paused.location()->lane() == &lane, "occupied on wake");
        paused.tryShift(target, LanePosition::Left, 8, 8);
        check.expect(paused.location()->lane() == &target, "fresh empty gap");
        paused.sleepingTick();
        check.near(paused.location()->error(), -2., "continue an active shift");
    }
    Car waiting("000006", road, lane, 192);
    waiting.tryShift(target, LanePosition::Left, 8, 8, &subject);
    check.expect(!waiting.decision()->isLaneChangeExecutable()
                 && waiting.location()->lane() == &lane, "occupied gap");
    waiting.tryShift(target, LanePosition::Left, 5, 6);
    check.expect(waiting.location()->lane() == &lane, "source one tick short");
    waiting.tryShift(target, LanePosition::Left, 6, 5);
    check.expect(waiting.location()->lane() == &lane, "target one tick short");

    // Repeat in default mode. A full six-tick shift may finish exactly on
    // the boundary. Reverse next to ensure no signed speed is carried over.
    app.getGVManager().resetFlag("FLAG_DYNAMIC_LANE_LOOKAHEAD", false);
    waiting.tryShift(target, LanePosition::Left, 8, 8, &subject);
    waiting.tryShift(target, LanePosition::Left, 6, 5);
    check.expect(waiting.location()->lane() == &lane, "default recheck after gap");
    for (const auto side : {LanePosition::Left, LanePosition::Right})
    {
        const bool left = side == LanePosition::Left;
        auto& destination = left ? target : lane;
        const double room = left ? 6. : 8.;
        waiting.tryShift(destination, side, room, room);
        check.expect(waiting.location()->lane() == &destination, "starting lane");
        check.near(waiting.location()->error(), left ? -2.5 : 2.5, "first tick direction");
        for (int step = 1; step < 6; ++step)
        {
            check.expect(waiting.decision()->isLaneChangeActive(), "lateral movement");
            waiting.advanceShift();
        }
        check.expect(!waiting.decision()->isLaneChangeActive(), "completed on sixth tick");
        check.near(waiting.location()->error(), 0., "lateral offset cleared");
    }

    return check.failures ? 1 : 0;
}

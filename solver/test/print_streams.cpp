#include "../AppMates.hpp"
#include "../GVInitializer.hpp"
#include "../GVManager.hpp"
#include "../Intersection.hpp"
#include "../RoutingLink.hpp"
#include "../RoutingNode.hpp"
#include "../Section.hpp"
#include "../Signal.hpp"
#include "../SignalCycle.hpp"
#include <iostream>
#include <sstream>
#include <string>

namespace
{
    // A stream comparison alone would miss fields omitted in both modes.
    template<class T>
    bool checkPrint(const char* name, T& object, const std::string& expected)
    {
        std::ostringstream dest, leaked, direct;
        auto* saved = std::cout.rdbuf(leaked.rdbuf());
        object.print(dest);
        std::cout.rdbuf(saved);

        std::cout.rdbuf(direct.rdbuf());
        object.print(std::cout);
        std::cout.rdbuf(saved);

        if (!leaked.str().empty() || dest.str() != expected || direct.str() != expected)
        {
            std::cerr << name << "\nexpected [" << expected << "]\nrequested ["
                      << dest.str() << "]\nstdout leak [" << leaked.str()
                      << "]\ndirect [" << direct.str() << "]\n";
            return false;
        }
        return true;
    }

    bool checkSettingsAndSignal(GVManager& gv)
    {
        // Keep the full settings fixture independent of platform defaults.
        gv.resetFlag("FLAG_VERBOSE", true);
        gv.setNewNumeric("TEST_NUMBER", 12.5);
        gv.setNewString("TEST_STRING", "route");
        bool ok = checkPrint("GVManager", gv,
            "*** Global Variables ***\nMAX_TIME=3600000\nFLAG_VERBOSE=true\n"
            "TEST_NUMBER=12.5\nTEST_STRING:route\n");

        Signal signal;
        signal.addCycle(new SignalCycle(&signal, 0, 0, 5000));
        signal.addCycle(new SignalCycle(&signal, 1, 5000, 10000));
        ok &= checkPrint("Signal", signal,
            "signal[0]\ncycle[0:0]:(0, 5000)/0\ncycle[0:1]:(5000, 10000)/0\n");
        return ok;
    }
}

int main(int argc, char** argv)
{
    AppMates app(3600000);
    auto& gv = app.getGVManager();
    gv.setNewFlag("FLAG_VERBOSE", false);
    const std::string mode = argc == 2 ? argv[1] : "";
    if (mode == "settings-signal")
    {
        return checkSettingsAndSignal(gv) ? 0 : 1;
    }

    GVInitializer::initialize("./", 0);
    using Point = amu::geometry::AmuPoint;
    Intersection a("000001", "11", nullptr), b("000002", "1111", nullptr),
        c("000003", "1111", nullptr), d("000004", "11", nullptr);
    int x = 0;
    for (auto* junction : {&a, &b, &c, &d})
    {
        junction->setRDTable(nullptr);
        junction->setCenter(Point(x, 0, 0));
        x += 100;
    }
    a.setNext(&b);
    b.setNext(&a);
    b.setNext(&c);
    c.setNext(&b);
    c.setNext(&d);
    d.setNext(&c);
    Section ab("000001000002", &a, &b, nullptr);
    Section bc("000002000003", &b, &c, nullptr);
    Section cd("000003000004", &c, &d, nullptr);
    ab.setCenter(Point(50, 0, 0));
    bc.setCenter(Point(150, 0, 0));
    cd.setCenter(Point(250, 0, 0));

    const VehicleType ev(VehicleCategory::EV, 1);
    bc.addAllowedVehicleType(true, ev);
    bc.addRoutingProbability(true, ev, 0.25);
    RoutingNode start(&ab, true), mid(&bc, true), end(&cd, true);
    mid.setLowestNode(&mid);
    mid.setProperty();
    using Type = RoutingLink::RoutingLinkType;
    if (mode == "missing-intersection")
    {
        // renewDynamicCosts reads the begin node before checking the junction.
        RoutingLink broken(nullptr, &start, &mid);
        broken.setLinkType(Type::FLAT);
        broken.setId("PR103-ID");
        broken.renewDynamicCosts();
        return 0; // Unexpected success, checked by the parent process.
    }

    RoutingLink initial(nullptr, nullptr, nullptr);
    initial.setLinkType(Type::FLAT);
    RoutingLink left(&b, &start, &mid), right(&c, &mid, &end);
    left.setId("left");
    right.setId("right");
    RoutingLink aggregate(nullptr, &start, &end);
    aggregate.setId("aggregate");
    aggregate.setRank(1);
    aggregate.setLinkType(Type::FLAT);
    aggregate.addLowerLink(&left);
    aggregate.addLowerNode(&mid);
    aggregate.addLowerLink(&right);
    aggregate.setProperty();
    aggregate.renewTimeCost(12.5);

    bool ok = true;
    for (bool verbose : {false, true})
    {
        gv.resetFlag("FLAG_VERBOSE", verbose);
        ok &= checkPrint("initial", initial,
            "RoutingLink ID: " + initial.id() + ", Intersectioin: none\n"
            "  LinkType: flat\n  Costs: 0, 0, 0, 0, 0, 0, 0, \n"
            + (verbose ? "\n" : ""));
        ok &= checkPrint("aggregate", aggregate,
            "RoutingLink ID: aggregate, Intersectioin: none\n"
            "  LinkType: flat\n  LowerLinks: left, right, \n"
            "  LowerNodes: " + mid.id() + ", \n  IncludedLowestNodes: " + mid.id()
            + ", \n  Costs: 0, 12.5, 0, 0, 0, 0, 0, \n"
            + (verbose ? "AllowList: 8-1 \n" : "")
            + "  RoutingProbability: (8-1, 0.25), \n");
    }
    return ok ? 0 : 1;
}

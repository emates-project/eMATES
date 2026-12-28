#include "charging_fixture.hpp"
#include "../io/LaneBundleBuildDirector.hpp"
#include "../io/LaneBundleBuilder.hpp"
#include <sstream>

namespace
{
    struct Builder : LaneBundleBuilder
    {
        Builder(Intersection& node, bool succeeds)
            : LaneBundleBuilder(nullptr), success(succeeds) { _bundle = &node; }
        bool createInternalStructure() override { ++built; return success; }
        bool setLaneConnection() override { ++connected; return true; }
        bool success;
        int built = 0, connected = 0;
    };

    struct Director : LaneBundleBuildDirector
    {
        Director(Builder& a, Builder& b, Builder& c)
            : LaneBundleBuildDirector(nullptr, nullptr) { _builders = {&a, &b, &c}; }
    };
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    for (int fail : {0, 1, 2, 3})
    {
        Intersection a("000001", "1111", nullptr), b("000002", "1111", nullptr),
                     c("000003", "1111", nullptr);
        Builder first(a, fail != 0), middle(b, fail != 1), last(c, fail != 2);
        Director director(first, middle, last);
        std::ostringstream error;
        auto* original = std::cerr.rdbuf(error.rdbuf());
        // Mirror the short-circuit contract in RoadMapBuilder::buildRoadMap.
        bool ok = director.createInternalStructure() && director.setLaneConnection();
        std::cerr.rdbuf(original);
        check.expect(ok == (fail == 3), "return status");
        Builder* builders[] = {&first, &middle, &last};
        for (int i = 0; i < 3; ++i)
        {
            check.expect(builders[i]->built == (i <= fail), "build exactly the prefix");
            check.expect(builders[i]->connected == ok, "no connection on failure");
        }
        if (ok) check.expect(error.str().empty(), "no error on success");
        else check.expect(error.str().find(builders[fail]->laneBundle()->id())
                              != std::string::npos, "identify failed bundle");
    }
    return check.failures ? 1 : 0;
}

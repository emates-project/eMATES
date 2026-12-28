#include "charging_fixture.hpp"
#include "../CSNodeNormal.hpp"
#include "../ODNode.hpp"
#include "../RelativeDirectionTable.hpp"
#include <cstring>
#include <new>

namespace
{
    struct CountedTable : RelativeDirectionTableTerminal
    {
        explicit CountedTable(int& count) : destroyed(count) {}
        ~CountedTable() override { ++destroyed; }
        int& destroyed;
    };

    template<class Node>
    void checkLifetime(const char* type, charging_test::Checks& check)
    {
        // Do not let a zero-filled allocation hide uninitialized ownership.
        alignas(Node) unsigned char storage[sizeof(Node)];
        std::memset(storage, 0xa5, sizeof(storage));
        auto* fresh = new (storage) Node("000001", type, nullptr);
        fresh->~Node();
        {
            Node partial("000002", type, nullptr);
            partial.setNext(&partial);
        }
        int destroyed = 0;
        {
            Node complete("000003", type, nullptr);
            auto* table = new CountedTable(destroyed);
            complete.setRDTable(table);
            complete.setRDTable(table);
            check.expect(destroyed == 0, "same table remains alive");
            complete.setRDTable(new CountedTable(destroyed));
            check.expect(destroyed == 1, "release replaced table once");
        }
        check.expect(destroyed == 2, "release final table once");
    }
}

int main()
{
    AppMates app(3600000);
    charging_test::initialize(app);
    charging_test::Checks check;
    checkLifetime<Intersection>("111111", check);
    checkLifetime<ODNode>("11", check);
    checkLifetime<CSNodeFast>("1111", check);
    checkLifetime<CSNodeNormal>("11", check);
    return check.failures ? 1 : 0;
}

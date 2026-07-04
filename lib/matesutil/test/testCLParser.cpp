/**
 * @file testCLParser.cpp
 */
#include <AmuCLParser.hpp>
#include <iostream>

using namespace std;

namespace
{
    const void sampleFunc(const vector<string>& args)
    {
        cout << __FUNCTION__ << " called" << endl;
        for (const auto& itr : args)
        {
            cout << "  args=" << itr << endl;
        }
    }
}

//==============================================================================
int main(int argc, char* argv[])
{
    amu::commandline_parser::AmuCLParser parser;

    parser.addOption("t", "time", 1, "description for option time", sampleFunc);
    parser.addOption("s", "size", 0, "description for option size", sampleFunc);
    parser.printOptions(std::cout);

    parser.parseArguments(argc, argv);

    return true;
}

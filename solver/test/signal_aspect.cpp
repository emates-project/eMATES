#include "../SignalAspect.hpp"

int main(int argc, char** argv)
{
    using Main = SignalColor::MainState;
    using Sub = SignalColor::SubState;
    using Walker = SignalColor::WalkerState;
    std::vector<SignalAspect::State> states {
        {Main::BLUE, Sub::NONE, Walker::RED},
        {Main::YELLOW, Sub::LEFT, Walker::NONE},
        {Main::RED, Sub::RIGHT, Walker::BLUE},
    };
    SignalAspect aspect(states);
    if (argc == 2)
    {
        // Invalid directions must terminate even when assertions are disabled.
        aspect.colors(std::atoi(argv[1]));
        return EXIT_SUCCESS;
    }

    const SignalAspect& alias = aspect;
    aspect = alias;
    SignalAspect copy;
    copy = aspect;
    for (const auto* current : {&aspect, &copy})
    {
        if (current->numDirections() != 3)
        {
            return EXIT_FAILURE;
        }
        for (int i = 0; i < 3; ++i)
        {
            const auto& expected = states[i];
            const auto& actual = current->colors(i);
            if (actual.main != expected.main || actual.sub != expected.sub
                || actual.walker != expected.walker
                || current->mainColor(i) != expected.main
                || current->subColor(i) != expected.sub
                || current->walkerColor(i) != expected.walker)
            {
                return EXIT_FAILURE;
            }
        }
    }
    return EXIT_SUCCESS;
}

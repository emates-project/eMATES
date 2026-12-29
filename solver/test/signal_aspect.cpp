#include "../SignalAspect.hpp"
#include "../YellowDecision.hpp"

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

    if (yellow::goProbability(40, 40, .25) != .5
        || yellow::goProbability(30, 40, 0) != .5
        || yellow::goProbability(35, 40, 1) <= yellow::goProbability(35, 40, .25)
        || yellow::goProbability(45, 40, 1) >= yellow::goProbability(45, 40, .25)
        || yellow::goProbability(50, 40, 1.e300) != 0
        || yellow::goProbability(30, 40, 1.e300) != 1)
        return EXIT_FAILURE;
    for (double distance : {35., 40., 45.})
    {
        int go = 0;
        const double p = yellow::goProbability(distance, 40, .25);
        for (unsigned seed = 0; seed < 10000; ++seed)
        {
            const double draw = yellow::draw(seed, 23000);
            if (draw < 0 || draw >= 1 || draw != yellow::draw(seed, 23000))
                return EXIT_FAILURE;
            if (draw < p) ++go;
        }
        if (std::abs(go / 10000. - p) > .02) return EXIT_FAILURE;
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

#pragma once

#include "Config.hpp"

namespace ev_energy
{
    // A legacy combined load occupies the base column with split=false.
    struct AuxiliaryPower
    {
        double baseW = DEFAULT_EV_AUXILIARY_W;
        double hvacW = 0;
        bool split = false;

        double totalW() const { return baseW + hvacW; }
    };

    // Requested on-road energy, before battery limits. Stopped energy is a subset.
    struct AuxiliaryEnergy
    {
        double baseJ = 0;
        double hvacJ = 0;
        double stoppedBaseJ = 0;
        double stoppedHvacJ = 0;

        void record(const AuxiliaryPower& load, double seconds, bool stopped)
        {
            const double base = load.baseW * seconds;
            const double hvac = load.hvacW * seconds;
            baseJ += base;
            hvacJ += hvac;
            if (stopped)
            {
                stoppedBaseJ += base;
                stoppedHvacJ += hvac;
            }
        }
    };
}

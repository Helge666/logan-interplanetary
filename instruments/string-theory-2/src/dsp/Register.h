#pragma once

// One register (voice) of the left board: footage bus -> passive CR ladder -> 10KA drawbar pot
// -> 100n + 47K -> LM3900 summing node. The bus is driven by the keying cells' output resistors
// (330K..680K), i.e. it is effectively current-driven.
//
// Main output: current through the wiper path into the summer (virtual ground).
// Aux output: current through the unfiltered 100K path from the register input to another summer
// (used by the modes; only present on some registers).

#include "Components.h"
#include "RcNetwork.h"

#include <algorithm>
#include <cmath>

namespace logan
{
class Register
{
public:
    void configure (const hw::Ladder& ladder, bool hasDirectPath)
    {
        using K = Net::Kind;
        net.clear();
        const bool hasLadder = ladder.c1 > 0.0;
        // nodes: 0 = bus/input, [1, 2 = ladder internals], top = pot top, wiper, sum = summer side of 100n
        int top = 0;
        if (hasLadder)
        {
            net.setNumNodes (6);
            net.add (K::capacitor, 0, 1, ladder.c1);
            net.add (K::resistor, 1, -1, hw::kLadderR1);
            net.add (K::capacitor, 1, 2, ladder.c2);
            net.add (K::resistor, 2, -1, hw::kLadderR2);
            net.add (K::capacitor, 2, 3, ladder.c3);
            top = 3;
        }
        else
            net.setNumNodes (3);
        const int wiper = top + 1, sum = top + 2;
        potUpper = net.add (K::resistor, top, wiper, hw::kPotR);
        potLower = net.add (K::resistor, wiper, -1, hw::kPotR);
        net.add (K::resistor, wiper, sum, hw::kWiperR);
        net.add (K::capacitor, sum, -1, hw::kWiperC, 1);
        if (hasDirectPath)
            net.add (K::resistor, 0, -1, hw::kDirectR, 2);
        // Bus leakage to ground: keeps the DC operating point of capacitor-only inputs finite.
        net.add (K::resistor, 0, -1, 1.0e6);
        setLevel (1.0);
    }

    // 10KA (log) pot taper: wiper position for a slider travel 0..1 (10 % at mid travel).
    static double taper (double travel)
    {
        travel = std::clamp (travel, 0.0, 1.0);
        constexpr double k = 4.394449154672439; // 2 ln 9
        return (std::exp (k * travel) - 1.0) / (std::exp (k) - 1.0);
    }

    // Drawbar position 0..1 (slider travel).
    void setLevel (double travel)
    {
        const double alpha = taper (travel);
        if (std::fabs (alpha - wiperAlpha) > 1e-12)
        {
            wiperAlpha = alpha;
            net.setValue (potUpper, std::max ((1.0 - alpha) * hw::kPotR, 1.0));
            net.setValue (potLower, std::max (alpha * hw::kPotR, 1.0));
            dirty = true;
        }
    }

    void prepare (double sampleRate)
    {
        fs = sampleRate;
        net.prepare (fs);
        dirty = false;
    }

    void reset() { net.reset(); }

    // Input: bus current (A). Returns the summer input current (A); aux() is the direct-path current.
    double process (double busCurrent)
    {
        if (dirty)
        {
            net.prepare (fs);
            dirty = false;
        }
        return net.process (busCurrent);
    }

    double aux() const { return net.aux(); }

private:
    using Net = RcNetwork<6, 12>;
    Net net;
    int potUpper = 0, potLower = 0;
    double wiperAlpha = -1.0;
    double fs = 48000.0;
    bool dirty = true;
};
} // namespace logan

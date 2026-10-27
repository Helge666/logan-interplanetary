#pragma once

// Small linear RC network solved per sample by modified nodal analysis with trapezoidal
// (bilinear) companion models for the capacitors. Exact at any sample rate up to the usual
// bilinear frequency warping, which is negligible for the sub-kHz corners used here.
//
// Ground (node -1) can also stand for an op-amp virtual ground: the current into it through a
// "probe" element is the network's output.

#include <array>
#include <cmath>

namespace logan
{
template <int MaxNodes, int MaxElements>
class RcNetwork
{
public:
    enum class Kind
    {
        resistor,
        capacitor
    };

    struct Element
    {
        Kind kind;
        int a, b;     // nodes, -1 = ground
        double value; // ohm or farad
        int probe;    // 0: none, 1: current a -> b summed into the main output, 2: into aux()
    };

    void clear()
    {
        numNodes = 0;
        numElements = 0;
    }

    void setNumNodes (int n) { numNodes = n; }

    int add (Kind k, int a, int b, double value, int probe = 0)
    {
        elements[(size_t) numElements] = { k, a, b, value, probe };
        return numElements++;
    }

    void setValue (int element, double value) { elements[(size_t) element].value = value; }

    // Builds and inverts the system matrix. Call after topology/value changes and on sample-rate change.
    void prepare (double sampleRate)
    {
        fs = sampleRate;
        std::array<std::array<double, kCols>, kRows> m {};
        for (int i = 0; i < numElements; ++i)
        {
            const auto& e = elements[(size_t) i];
            const double g = conductance (e);
            stamp (m, e.a, e.b, g);
        }
        for (int i = 0; i < numNodes; ++i)
        {
            m[(size_t) i][(size_t) (numNodes + i)] = 1.0;
            if (std::fabs (m[(size_t) i][(size_t) i]) < 1e-30)
                m[(size_t) i][(size_t) i] = 1e-12; // floating node guard
        }
        // Gauss-Jordan inversion
        for (int c = 0; c < numNodes; ++c)
        {
            int piv = c;
            for (int r = c + 1; r < numNodes; ++r)
                if (std::fabs (m[(size_t) r][(size_t) c]) > std::fabs (m[(size_t) piv][(size_t) c]))
                    piv = r;
            std::swap (m[(size_t) c], m[(size_t) piv]);
            const double d = 1.0 / m[(size_t) c][(size_t) c];
            for (int k = 0; k < 2 * numNodes; ++k)
                m[(size_t) c][(size_t) k] *= d;
            for (int r = 0; r < numNodes; ++r)
                if (r != c)
                {
                    const double f = m[(size_t) r][(size_t) c];
                    for (int k = 0; k < 2 * numNodes; ++k)
                        m[(size_t) r][(size_t) k] -= f * m[(size_t) c][(size_t) k];
                }
        }
        for (int r = 0; r < numNodes; ++r)
            for (int c = 0; c < numNodes; ++c)
                inv[(size_t) r][(size_t) c] = m[(size_t) r][(size_t) (numNodes + c)];
    }

    void reset()
    {
        v.fill (0.0);
        history.fill (0.0);
        current.fill (0.0);
    }

    // Injects `inputCurrent` (A) into node 0, advances one sample, returns the main probe current (A).
    double process (double inputCurrent)
    {
        std::array<double, kRows> rhs {};
        rhs[0] = inputCurrent;
        for (int i = 0; i < numElements; ++i)
        {
            const auto& e = elements[(size_t) i];
            if (e.kind == Kind::capacitor)
            {
                const double h = history[(size_t) i];
                if (e.a >= 0) rhs[(size_t) e.a] += h;
                if (e.b >= 0) rhs[(size_t) e.b] -= h;
            }
        }
        for (int r = 0; r < numNodes; ++r)
        {
            double s = 0.0;
            for (int c = 0; c < numNodes; ++c)
                s += inv[(size_t) r][(size_t) c] * rhs[(size_t) c];
            v[(size_t) r] = s;
        }
        double out = 0.0;
        auxOut = 0.0;
        for (int i = 0; i < numElements; ++i)
        {
            const auto& e = elements[(size_t) i];
            const double vab = (e.a >= 0 ? v[(size_t) e.a] : 0.0) - (e.b >= 0 ? v[(size_t) e.b] : 0.0);
            const double g = conductance (e);
            double ia;
            if (e.kind == Kind::capacitor)
            {
                ia = g * vab - history[(size_t) i];
                history[(size_t) i] = g * vab + ia;
            }
            else
                ia = g * vab;
            current[(size_t) i] = ia;
            if (e.probe == 1)
                out += ia;
            else if (e.probe == 2)
                auxOut += ia;
        }
        return out;
    }

    double nodeVoltage (int n) const { return v[(size_t) n]; }
    double aux() const { return auxOut; } // aux probe current of the last process() call

private:
    double conductance (const Element& e) const
    {
        return e.kind == Kind::resistor ? 1.0 / e.value : 2.0 * e.value * fs;
    }

    template <typename M>
    static void stamp (M& m, int a, int b, double g)
    {
        if (a >= 0) m[(size_t) a][(size_t) a] += g;
        if (b >= 0) m[(size_t) b][(size_t) b] += g;
        if (a >= 0 && b >= 0)
        {
            m[(size_t) a][(size_t) b] -= g;
            m[(size_t) b][(size_t) a] -= g;
        }
    }

    static constexpr auto kRows = static_cast<std::size_t> (MaxNodes);
    static constexpr auto kCols = 2 * kRows;
    static constexpr auto kElems = static_cast<std::size_t> (MaxElements);

    double fs = 48000.0;
    double auxOut = 0.0;
    int numNodes = 0, numElements = 0;
    std::array<Element, kElems> elements {};
    std::array<std::array<double, kRows>, kRows> inv {};
    std::array<double, kRows> v {};
    std::array<double, kElems> history {};
    std::array<double, kElems> current {};
};
} // namespace logan

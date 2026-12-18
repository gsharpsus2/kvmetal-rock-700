#pragma once
#include <algorithm>
#include <array>
#include <cassert>

namespace rock700 {

// Passive RC section between ideal buffers. Node -1 is the input, -2 ground.
// Stamp resistors in ohms and capacitors in farads. Eliminate node voltages
// at control rate. Audio state is capacitor history in volts, independent of
// pot resistances. Trapezoidal rule: i = 2 fs C (v - h), h' = 2 v - h.
template<int Nodes, int Caps, int Outputs=1>
class RcNetwork {
    using Row = std::array<double, Caps + 1>;
    static_assert(Outputs==1 || Outputs==2);
    using Matrix = std::array<Row, Caps + Outputs>;
    Matrix transfer_{}, target_{}, step_{};
    int remaining_ = 0;
    Row history_{};

public:
    struct Circuit {
        double fs;
        double g[Nodes][Nodes]{};
        Row rhs[Nodes]{};
        int plus[Caps]{}, minus[Caps]{};
        int count = 0;

        explicit Circuit(double rate) : fs(rate) {}

        void branch(int a, int b, double y) {
            if (a < 0) return;
            g[a][a] += y;
            if (b >= 0) g[a][b] -= y;
            else if (b == -1) rhs[a][Caps] += y;
        }

        void r(int a, int b, double ohms) {
            const double y = 1 / std::max(ohms, 1.0); // contact resistance at stops
            branch(a,b,y);
            branch(b,a,y);
        }

        void c(int a, int b, double farads) {
            assert(count < Caps);
            const double y = 2 * fs * farads;
            branch(a,b,y);
            branch(b,a,y);
            if (a >= 0) rhs[a][count] += y;
            if (b >= 0) rhs[b][count] -= y;
            plus[count] = a;
            minus[count++] = b;
        }
    };

    void configure(Circuit& net, int output, int samples=0, bool mute=false, int second=-1) noexcept {
        assert(net.count == Caps);
        // Positive definite grounded conductance matrix.
        auto& g = net.g;
        auto& rhs = net.rhs;
        for (int i = 0; i < Nodes; ++i) {
            const double inv = 1 / g[i][i];
            for (int k = i+1; k < Nodes; ++k) g[i][k] *= inv;
            for (auto& x : rhs[i]) x *= inv;
            for (int j = 0; j < Nodes; ++j) {
                if (i == j) continue;
                const double f = g[j][i];
                for (int k = i+1; k < Nodes; ++k) g[j][k] -= f * g[i][k];
                for (int k = 0; k <= Caps; ++k) rhs[j][k] -= f * rhs[i][k];
            }
        }
        auto coeff = [&](int node, int k) {
            if (node >= 0) return rhs[node][k];
            return node == -1 && k == Caps ? 1.0 : 0.0;
        };
        for (int i = 0; i < Caps; ++i) {
            for (int k = 0; k <= Caps; ++k)
                target_[i][k] = 2 * (coeff(net.plus[i],k) - coeff(net.minus[i],k));
            target_[i][i] -= 1;
        }
        target_[Caps] = mute ? Row{} : rhs[output];
        if constexpr (Outputs==2) { assert(second>=0); target_[Caps+1]=rhs[second]; }
        // Interpolate the solved network in capacitor-history coordinates.
        // The capacitances and the ordering of the branches stay fixed.
        remaining_ = samples;
        if (samples==0) transfer_=target_;
        else for (int i=0; i<Caps+Outputs; ++i)
            for (int j=0; j<=Caps; ++j)
                step_[i][j]=(target_[i][j]-transfer_[i][j])/samples;
    }

    void reset() noexcept {
        history_.fill(0);
        transfer_=target_;
        remaining_=0;
    }

    double process(double x, double* second=nullptr) noexcept {
        if (remaining_>0) {
            if (--remaining_==0) transfer_=target_;
            else for (int i=0; i<Caps+Outputs; ++i)
                for (int j=0; j<=Caps; ++j)
                    transfer_[i][j]+=step_[i][j];
        }
        history_[Caps] = x;
        std::array<double,Caps+Outputs> next{};
        for (int i = 0; i < Caps+Outputs; ++i)
            for (int j = 0; j <= Caps; ++j)
                next[i] += transfer_[i][j] * history_[j];
        for (int i=0; i<Caps; ++i) history_[i]=next[i];
        if constexpr (Outputs==2) { assert(second); *second=next[Caps+1]; }
        return next[Caps];
    }
};

} // namespace rock700

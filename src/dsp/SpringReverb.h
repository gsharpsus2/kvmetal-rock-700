#pragma once
#include <cmath>
#include <vector>

#include "Biquad.h"

// Spring-reverb approximation: a dispersive allpass chain (the "boing" of a
// spring tank) feeding two damped combs. It is NOT a physical spring model and
// it is not tuned to the original tank. Only the general character is
// approximated.

namespace rock700 {

class SpringReverb {
public:
    void prepare(double fs) {
        fs_ = fs;
        // Dispersion: short allpass delays in milliseconds.
        const double apMs[kAllpass] = {2.3, 3.7, 5.9, 8.1};
        for (int i = 0; i < kAllpass; ++i) {
            ap_[i].init(static_cast<int>(apMs[i] * 0.001 * fs) + 1, 0.5);
        }
        // Two long combs with incommensurate delays so they do not ring together.
        const double combMs[kComb] = {31.7, 37.9};
        for (int i = 0; i < kComb; ++i) {
            comb_[i].init(static_cast<int>(combMs[i] * 0.001 * fs) + 1, 0.72, 0.35);
        }
        using namespace design;
        inHp_.setCoeffs(highpass(fs, 150.0, 0.707));
        inLp_.setCoeffs(lowpass(fs, 5000.0, 0.707));
        reset();
    }

    void reset() noexcept {
        for (auto& a : ap_) a.clear();
        for (auto& c : comb_) c.clear();
        inHp_.reset();
        inLp_.reset();
    }

    // Returns the wet (reverb-only) signal.
    double process(double x) noexcept {
        double y = inLp_.process(inHp_.process(x));
        for (auto& a : ap_) y = a.process(y);
        double sum = 0.0;
        for (auto& c : comb_) sum += c.process(y);
        return 0.25 * sum;
    }

private:
    static constexpr int kAllpass = 4;
    static constexpr int kComb = 2;

    struct AllPass {
        std::vector<double> buf;
        int idx = 0;
        double g = 0.5;

        void init(int delay, double gain) {
            buf.assign(static_cast<size_t>(delay), 0.0);
            idx = 0;
            g = gain;
        }
        void clear() { std::fill(buf.begin(), buf.end(), 0.0); }

        double process(double x) noexcept {
            const double wd = buf[static_cast<size_t>(idx)];
            const double w = x + g * wd;
            buf[static_cast<size_t>(idx)] = w;
            idx = (idx + 1) % static_cast<int>(buf.size());
            return wd - g * w;
        }
    };

    struct DampedComb {
        std::vector<double> buf;
        int idx = 0;
        double fb = 0.84, damp = 0.35, lp = 0.0;

        void init(int delay, double feedback, double damping) {
            buf.assign(static_cast<size_t>(delay), 0.0);
            idx = 0;
            fb = feedback;
            damp = damping;
            lp = 0.0;
        }
        void clear() { std::fill(buf.begin(), buf.end(), 0.0); lp = 0.0; }

        double process(double x) noexcept {
            const double out = buf[static_cast<size_t>(idx)];
            lp = out * (1.0 - damp) + lp * damp;
            buf[static_cast<size_t>(idx)] = x + fb * lp;
            idx = (idx + 1) % static_cast<int>(buf.size());
            return out;
        }
    };

    double fs_ = 48000.0;
    AllPass ap_[kAllpass];
    DampedComb comb_[kComb];
    Biquad inHp_, inLp_;
};

}  // namespace rock700

#pragma once
#include <cmath>

namespace rock700 {

// Passive one-port fit to the KVMetal 12-75 impedance magnitude (datasheet page 1).
// At each step the terminal voltage is z * current + history. All
// reactances use the trapezoidal rule. The PDF supplies no phase data.
class SpeakerLoad {
    static constexpr double tau = 6.283185307179586;

    // Parallel R, L and optional C. The two RL branches approximate
    // frequency-dependent coil losses; the RLC branch models cone motion.
    struct Branch {
        double z=0, gl=0, gc=0, hl=0, hc=0;
        void prepare(double fs, double r, double l, double c=0) noexcept {
            gl = 1/(2*fs*l);
            gc = 2*fs*c;
            z = 1/(1/r + gl + gc);
            reset();
        }
        void reset() noexcept { hl = hc = 0; }
        double history() const noexcept { return -z*(hl+hc); }
        void advance(double current) noexcept {
            const double v = z*current + history();
            hl += 2*gl*v;
            hc = -hc - 2*gc*v;
        }
    };
    Branch cone_, loss1_, loss2_;
    double coil_=0, history_=0, z_=0;
public:
    void prepare(double fs) noexcept {
        constexpr double w = tau*98.825, rp = 34.352, q = 5.317;
        cone_.prepare(fs,rp,rp/(w*q),q/(w*rp));
        loss1_.prepare(fs,6.928,6.928/(tau*958.58));
        loss2_.prepare(fs,30.227,30.227/(tau*18168.31));
        coil_ = 2*fs*.00026694;
        z_ = 7.44 + coil_ + cone_.z + loss1_.z + loss2_.z;
        reset();
    }
    void reset() noexcept {
        cone_.reset(); loss1_.reset(); loss2_.reset();
        history_ = 0;
    }
    double impedanceStep() const noexcept { return z_; }
    double history() const noexcept {
        return history_ + cone_.history() + loss1_.history() + loss2_.history();
    }
    void advance(double current) noexcept {
        history_ = -history_ - 2*coil_*current;
        cone_.advance(current);
        loss1_.advance(current);
        loss2_.advance(current);
    }
};

} // namespace rock700

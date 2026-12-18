#pragma once
#include <cmath>
#include "RcNetwork.h"
#include "Ramp.h"
#include "AnalogParts.h"

namespace rock700 {

// Schematic 050377 rev A. 15A pots approximated by a power curve passing
// through 15% at centre. B pots assumed linear. Values use the host 0..10.
inline double taper15A(double knob) noexcept {
    return std::pow(std::clamp(knob * .1, 0., 1.), 2.736965594);
}

class NormalTone {
    using Network = RcNetwork<5,3>;
    Network net_;
    double fs_ = 0, bass_ = -1, mid_ = -1, treble_ = -1;
public:
    template<class Circuit>
    static void stamp(Circuit& n, int source, double bass, double mid, double treble) {
        const double t = taper15A(treble);
        n.r(source,0,22e3);                // R9
        n.c(0,1,470e-9);              // C5
        n.c(0,2,220e-9);              // C6
        n.c(source,3,270e-12);            // C7
        n.r(3,4,50e3*(1-t));          // R10 upper
        n.r(4,1,50e3*t);              // R10 lower
        n.r(1,2,50e3*taper15A(bass)); // R11
        n.r(2,-2,300+2e3*taper15A(mid)); // R12 + R13
        n.r(4,-2,202e3);              // R14 + R15
    }
    void prepare(double fs) {
        fs_ = fs;
        bass_ = -1;
        setControls(5,5,5);
        reset();
    }
    void reset() noexcept { net_.reset(); }
    void setControls(double bass, double mid, double treble, int samples=0) {
        if (bass == bass_ && mid == mid_ && treble == treble_) return;
        bass_ = bass;
        mid_ = mid;
        treble_ = treble;
        Network::Circuit n(fs_);
        stamp(n,-1,bass,mid,treble);
        net_.configure(n,4,samples);
    }
    double process(double x) noexcept {
        return net_.process(x) * (180.0/202.0);
    }
};

// U1B ideal non-inverting stage. The grounded wiper of R19 splits its
// track between the feedback leg and output load (050377, bottom of U1B).
class NormalVolume {
    TL072Output u1b_;
    RcNetwork<2,2> leg_;
    RcNetwork<2,1> output_;
    double fs_ = 0, setting_ = -1, k_ = 0, memory_ = 0;
public:
    void prepare(double fs) {
        fs_ = fs;
        u1b_.prepare(fs);
        k_ = 2 * fs * 220e3 * 100e-12; // R16 / C8
        setting_ = -1;
        setVolume(5);
        reset();
    }

    void setVolume(double knob, int samples=0) {
        if (setting_ == knob) return;
        setting_ = knob;
        const double track = 5000 * knob;
        RcNetwork<2,2>::Circuit a(fs_);
        a.r(-1,0,7500);               // R17
        a.c(0,1,2.2e-6);             // C9
        a.r(1,-2,50e3-track);         // R19 CCW end
        a.c(1,-2,3300e-12);          // C11
        leg_.configure(a,0,samples);

        RcNetwork<2,1>::Circuit b(fs_);
        b.r(-1,0,2200);               // R18
        b.c(0,1,22e-6);               // C10
        b.r(1,-2,track);              // R19 CW end
        b.r(1,-2,182e3);              // R20 + R21, assumed virtual ground
        output_.configure(b,1,samples,knob==0);
    }

    void reset() noexcept { u1b_.reset(); leg_.reset(); output_.reset(); memory_ = 0; }

    double process(double input, double& tp4) noexcept {
        const double current = (input - leg_.process(input)) / 7500;
        const double u = current * 220e3 / (1+k_);
        const double drop = u + memory_;
        memory_ = u + (k_-1)/(k_+1) * drop;
        tp4 = u1b_.process(input + drop);
        return output_.process(tp4);
    }
};

class DriveTone {
    TL072Output u5b_;
    using Body = RcNetwork<5,4>;
    using Eq = RcNetwork<7,4>;
    Body body_;
    Eq eq_;
    double fs_ = 0, bass_ = -1, mid_ = -1, treble_ = -1, volume_ = -1;
    Ramp gain_, pole_;
    double feedback_ = 0;
public:
    void prepare(double fs) {
        fs_ = fs;
        u5b_.prepare(fs);
        bass_ = mid_ = volume_ = -1;
        setControls(5,5,5,5);
        reset();
    }
    void reset() noexcept { u5b_.reset(); gain_.finish(); pole_.finish(); body_.reset(); eq_.reset(); feedback_ = 0; }

    void setControls(double bass, double mid, double treble, double volume, int samples=0) {
        if (mid != mid_) {
            mid_ = mid;
            Body::Circuit n(fs_);
            n.r(-1,0,1e3);            // R42
            n.c(0,1,560e-12);         // C22
            n.c(0,2,47e-9);           // C23
            n.c(2,-2,47e-9);          // C24
            n.r(0,3,47e3);            // R43
            n.r(3,1,47e3);            // R45
            n.c(3,4,33e-9);           // C25
            n.r(2,-2,5000*(10-mid));  // R44 grounded wiper
            n.r(4,-2,5000*mid);
            n.r(1,-2,1e3);            // R46 to virtual ground
            body_.configure(n,1,samples);
        }
        if (volume != volume_) {
            volume_ = volume;
            // Inverting U5B, R47 from output to summing input, C26 in parallel.
            const double r = 100e3 * std::clamp(volume*.1,0.,1.);
            const double k = 2 * fs_ * r * 470e-12;
            gain_.set(-(r / 1e3) / (1+k),samples);
            pole_.set((k-1) / (k+1),samples);
        }
        if (bass == bass_ && treble == treble_) return;
        bass_ = bass;
        treble_ = treble;
        Eq::Circuit n(fs_);
        n.c(-1,0,100e-9);            // C27
        n.r(0,1,2200);               // R48
        n.c(1,2,470e-12);            // C28
        n.r(1,3,22e3);               // R49
        n.c(3,4,470e-9);             // C29
        n.c(3,5,220e-9);             // C30
        n.r(2,4,62e3);               // R50
        n.r(2,6,47e3+5000*(10-treble)); // R51 + R52 upper
        n.r(6,4,5000*treble);        // R52 lower
        n.r(4,5,50e3*taper15A(bass)); // R53
        n.r(5,-2,430);               // R54
        n.r(6,-2,220e3);             // R55
        eq_.configure(n,6,samples);
    }

    double processBody(double tp8) noexcept {
        const double gain = gain_.next();
        const double u = gain * body_.process(tp8);
        if (gain==0) feedback_=0;
        const double out = u + feedback_;
        feedback_ = u + pole_.next()*out;
        // Empirical TP9 trim (-1.0715 dB). The passive EQ and R56/R55
        // below use nominal parts and have no additional level fit.
        constexpr double tp9Trim=(1.7/6.5)/.29587529065;
        return u5b_.process(out*tp9Trim);
    }
    double processEq(double tp9) noexcept {
        return eq_.process(tp9) * (470./220.); // U4B R56/R55, polarity paired with U4A
    }
};

} // namespace rock700

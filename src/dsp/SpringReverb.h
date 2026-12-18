#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "AnalogParts.h"
#include "Biquad.h"

namespace rock700 {

// 8EB2C1B, schematic 050377. No recorded impulse is used. Voltage at TP12
// drives U6A, coil current excites three coupled round-trip paths.
class SpringReverb {
public:
    static constexpr double inputZ = 800, outputZ = 2575;
    static constexpr double inputR = 58, outputR = 200;
    static double inductance(double z, double r) noexcept {
        return std::sqrt(z*z-r*r)/(2*design::kPi*1000);
    }

    void prepare(double fs) {
        const double lin = inductance(inputZ,inputR);
        const double lout = inductance(outputZ,outputR);
        // U6A: V13/V+ = 1 + (R70 || (Rin+sLin))/(R71+1/sC34).
        constexpr double r70=4700, r71=47, c34=22e-6;
        const double a0 = r70+inputR;
        const double a1 = lin + a0*r71*c34;
        const double a2 = lin*r71*c34;
        send_.setCoeffs(analog(fs,a0,a1+r70*inputR*c34,a2+r70*lin*c34,a0,a1,a2));
        // Icoil = (V13-V+) / (Rin+sLin). Scale to nominal signal volts.
        const double k = 2*fs*lin;
        const double scale = inputZ * .09/1.2;
        current_.setCoeffs(design::normalise(scale,scale,0,inputR+k,inputR-k,0));
        u6a_.prepare(fs);
        u6b_.prepare(fs);

        // [E] One-way times and dispersion for the short tank. Decay
        // targets describe a 60 dB loss at low frequency, seconds.
        paths_[0].prepare(fs, .0267, .000091, .48, 1.85, 5900, .042);
        paths_[1].prepare(fs, .0313, .000102, .52, 2.12, 6500, .055);
        paths_[2].prepare(fs, .0361, .000113, .55, 2.38, 7100, .067);

        // Pickup inductance and C35. Mechanical and core losses are
        // represented by a loaded Q estimate, not by DC coil resistance alone.
        const double f0 = 1/(2*design::kPi*std::sqrt(lout*2.2e-9));
        pickup_.setCoeffs(design::lowpass(fs,f0,1.05));
        // U6B: 1 + (R73 || C36)/(R74 + 1/sC37).
        constexpr double r73=220e3, r74=1500, c36=100e-12, c37=470e-9;
        constexpr double b1 = r73*c36 + r74*c37;
        constexpr double b2 = r73*c36*r74*c37;
        recovery_.setCoeffs(analog(fs,1,b1+r73*c37,b2,1,b1,b2));
        capResistance_ = 1/(2*fs*15e-9); // C38

        reset();
    }

    void reset() noexcept {
        for (auto& p : paths_) p.reset();
        send_.reset(); current_.reset(); pickup_.reset();
        recovery_.reset(); charge_ = 0;
        u6a_.reset(); u6b_.reset();
        tp13_ = tp14_ = 0;
    }

    double driveVoltage() const noexcept { return tp13_; }
    double recoveryVoltage() const noexcept { return tp14_; }

    double process(double tp12, double position=1.) noexcept {
        // R68/R69 divider and fixed calibration to TP13 at 1 kHz.
        const double v = tp12 * (100./110.) * (1.2/1.35042671);
        tp13_ = u6a_.process(send_.process(v));
        const double force = current_.process(tp13_-v);
        // Estimated soft saturation of the transducer, unity slope at zero.
        const double excitation = force/std::sqrt(1.+.16*force*force);
        double wet = 0;
        for (auto& p : paths_) wet += p.process(excitation);
        // Weak coupling at the drive end. Rotations conserve reflected energy.
        rotate(paths_[0].reflected,paths_[1].reflected,.046);
        rotate(paths_[1].reflected,paths_[2].reflected,-.038);
        // [E] Electromechanical transfer at the pickup is unknown.
        const double pickup = pickup_.process(wet / 3) * .004;
        tp14_ = u6b_.process(recovery_.process(pickup));
        // R75 loaded by R76 + R77 with Q4 off. Trapezoidal C38 history.
        const double lower = 50e3*position;
        const double shunt = lower/(1+lower/2e6);
        const double i = (tp14_-charge_)/(capResistance_+50e3-lower+shunt);
        charge_ += 2*capResistance_*i;
        return i*shunt;
    }

private:
    // Bilinear transform of (b0 + b1*s + b2*s^2)/(a0 + a1*s + a2*s^2).
    static BiquadCoeffs analog(double fs,double b0,double b1,double b2,
                              double a0,double a1,double a2) noexcept {
        const double k = 2*fs;
        b1*=k; a1*=k; b2*=k*k; a2*=k*k;
        return design::normalise(b0+b1+b2,2*(b0-b2),b0-b1+b2,
                                 a0+a1+a2,2*(a0-a2),a0-a1+a2);
    }

    struct Delay {
        std::vector<double> data;
        size_t index = 0, valid = 0;
        void prepare(int samples) {
            data.resize(static_cast<size_t>(std::max(1,samples)));
        }
        // Invalidate in constant time on bypass. Old samples cannot be
        // read until a complete traversal has overwritten the buffer.
        void reset() noexcept { index=valid=0; }
        double read() const noexcept { return valid==data.size() ? data[index] : 0.; }
        double tick(double in) noexcept {
            const double y = read();
            if (valid<data.size()) ++valid;
            data[index] = in;
            if (++index == data.size()) index=0;
            return y;
        }
    };

    static void rotate(double& a,double& b,double sine) noexcept {
        const double cosine=std::sqrt(1.-sine*sine);
        const double x=a;
        a=cosine*x-sine*b;
        b=sine*x+cosine*b;
    }

    struct Spring {
        Delay forward, backward;
        std::array<Delay,8> dispersion;
        double filtered=0, bass=0, bassRate=0, bassLoss=0;
        double g=0, feedback=0, damping=0, reflected=0;
        void prepare(double fs,double seconds,double scatter,double coeff,double t60,double cutoff,double loss) {
            g = coeff;
            const int n = static_cast<int>(std::round(fs*seconds));
            forward.prepare(n);
            backward.prepare(n);
            double samples = 2.*n;
            // Two groups per direction with distinct dispersion peaks.
            constexpr double spacing[]{.74,1.08,1.43,.91, .82,1.16,1.34,.97};
            for (int i=0; i<8; ++i) {
                const int m=std::max(1,int(std::round(fs*scatter*.63*spacing[i])));
                dispersion[i].prepare(m);
                const double a=coefficient(i);
                samples += m*(1-a)/(1+a);
            }
            bassLoss=loss;
            bassRate=1-std::exp(-2*design::kPi*240/fs);
            damping=std::exp(-2*design::kPi*cutoff/fs);
            samples += 1+damping/(1-damping);
            feedback = std::pow(.001,samples/(fs*t60));
        }
        void reset() noexcept {
            forward.reset(); backward.reset();
            for (auto& d : dispersion) d.reset();
            filtered=bass=reflected=0;
        }
        double coefficient(int i) const noexcept { return (i&2) ? g*.68 : g; }
        double scatter(double x,int start) noexcept {
            for (int i=start; i<start+4; ++i) {
                const double a=coefficient(i);
                auto& d = dispersion[i];
                const double w = x - a*d.read();
                x = d.tick(w) + a*w;
            }
            return x;
        }
        double process(double x) noexcept {
            const double arrival = scatter(forward.tick(x+feedback*reflected),0);
            const double returning = scatter(backward.tick(arrival),4);
            bass += bassRate*(returning-bass);
            filtered += (1-damping)*(returning-bassLoss*bass-filtered);
            reflected=filtered;
            return arrival;
        }
    };

    Spring paths_[3];
    TL072Output u6a_, u6b_;
    Biquad send_, current_, pickup_, recovery_;
    double capResistance_=0, charge_=0;
    double tp13_=0, tp14_=0;
};

} // namespace rock700

// Standalone checks for the DSP core. No JUCE needed.
// Build (VS Developer prompt):  cl /std:c++17 /EHsc /O2 /I src tests\test_dsp.cpp
//
// These are sanity checks and one level calibration against the manual's test
// point. They do NOT prove the tone is right. That needs a listening test.

#include <cmath>
#include <cstdio>
#include <vector>
#include <utility>

#include "dsp/Presets.h"
#include "dsp/AmpChannel.h"

using rock700::Channel;
using rock700::Settings;

static int g_failures = 0;

static void check(bool ok, const char* what) {
    std::printf("[%s] %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++g_failures;
}

// Runs a sine through a fresh channel and returns the steady-state output RMS
// (digital units) and peak, after a settling time.
struct Measure { double rms; double peak; bool finite; };

static Measure runSine(const Settings& s, double fs, double freq, double amp,
                       double seconds = 1.0, double settle = 0.4) {
    Channel ch;
    ch.prepare(fs);
    ch.setSettings(s);
    const int n = static_cast<int>(fs * seconds);
    const int skip = static_cast<int>(fs * settle);
    double acc = 0.0, peak = 0.0;
    bool finite = true;
    for (int i = 0; i < n; ++i) {
        const double x = amp * std::sin(2.0 * 3.14159265358979323846 * freq * i / fs);
        const double y = ch.process(x);
        if (!std::isfinite(y)) finite = false;
        if (i >= skip) {
            acc += y * y;
            if (std::fabs(y) > peak) peak = std::fabs(y);
        }
    }
    return { std::sqrt(acc / (n - skip)), peak, finite };
}

int main() {
    const double fs = 192000.0;  // the plugin runs the core 4x oversampled

    // Normal headroom sweep, 1 kHz, integer periods after settling.
    for (double vol : {5., 8., 10.}) for (double db : {-30., -24., -18., -12., -6.}) {
        Settings cfg;
        cfg.volumeN=vol;
        cfg.reverb=0;
        cfg.cabinet=false;
        Channel amp;
        amp.prepare(fs);
        amp.setSettings(cfg);
        double a=0,b=0,total=0;
        const int n=19200;
        const double peak=std::pow(10.,db/20.);
        for (int i=-n;i<n;++i) {
            const double phase=2*3.141592653589793*i/192.;
            const double y=amp.process(peak*std::sin(phase));
            if (i<0) continue;
            a+=y*std::sin(phase);
            b+=y*std::cos(phase);
            total+=y*y;
        }
        const double fundamental=2*(a*a+b*b)/n;
        const double residual=total/fundamental-1;
        std::printf("Normal %.0f %.0f dBFS THD+N %.3f%%\n",vol,db,100*std::sqrt(std::abs(residual)));
        check(std::isfinite(residual) && residual>=-1e-9,"Normal sweep valid");
    }

    for (double freq : {100.,500.,1000.}) {
        Settings cfg;
        cfg.volumeN=8;
        cfg.bassN=cfg.midN=9;
        cfg.cabinet=false;
        cfg.reverb=0;
        Channel amp;
        amp.prepare(fs);
        amp.setSettings(cfg);
        double a=0,b=0,total=0;
        for (int i=-19200;i<19200;++i) {
            const double phase=2*rock700::design::kPi*i*freq/fs;
            const double y=amp.process(.25*std::sin(phase));
            if(i<0) continue;
            a+=y*std::sin(phase);
            b+=y*std::cos(phase);
            total+=y*y;
        }
        const double thd=std::sqrt(std::abs(9600*total/(a*a+b*b)-1));
        std::printf("Normal V8 B9 M9 %.0f Hz THD+N %.4f%%\n",freq,100*thd);
        check(thd<.001 && total>.001,"boosted clean EQ stays linear");
    }

    // Independent AC solution of U1A with pin 3 set to one volt.
    // Z = 1/(jw C2) = 1/(jw C3), A=1+Z/R7, B=1+R6/R8,
    // Iin=1/R7+(A-B)/R4, Vin=A+(R3+Z)*Iin, Vout=B+R5*(1/R8+(B-A)/R4).
    for (double rate : {176400.,192000.,384000.}) {
        struct InputRef { double hz, gain, ohms; };
        const InputRef refs[] = {
            {20,.365804,1666328}, {40,1.446303,835679}, {80,3.588289,652271},
            {100,3.895952,733972}, {220,4.000734,1293934},
            {1000,3.952113,1984532}, {8000,3.948956,2053842}
        };
        rock700::InputStage stage;
        stage.prepare(rate);
        const int n = static_cast<int>(rate/10);
        bool matches = true;
        for (auto ref : refs) {
            stage.reset();
            double signal = 0, current = 0;
            for (int i=0; i<2*n; ++i) {
                double amps;
                const double v = stage.process(.01*std::sin(2*rock700::design::kPi*i*ref.hz/rate),&amps);
                if (i>=n) { signal += v*v; current += amps*amps; }
            }
            const double gain = std::sqrt(signal*2/n)/.01;
            const double ohms = .01/std::sqrt(current*2/n);
            matches &= std::abs(gain/ref.gain-1)<.001 && std::abs(ohms/ref.ohms-1)<.001;
            if (ref.hz==1000) std::printf("      U1A: x%.4f, Zin %.3f Mohm\n",gain,ohms/1e6);
        }
        check(matches,"U1A voltage and input current versus AC reference");
        stage.reset();
        const double peak = stage.process(10);
        double tail = 0;
        for (int i=0; i<n; ++i) tail = stage.process(0);
        check(peak==13.5 && std::abs(tail)<1e-6, "U1A saturation recovery");
        stage.reset();
        check(stage.process(0)==0, "U1A reset clears input charge");
    }
    {
        rock700::TL072Output op;
        op.prepare(1e6);
        const double first = op.process(-50);
        const double second = op.process(50);
        check(first==-13.5 && second-first==20, "TL072 swing and slew");
        for (double r : {45., 3300., 50000.}) {
            const double source = .68 + .005*r;
            const double forward = rock700::diodePairVoltage(source,r);
            const double reverse = rock700::diodePairVoltage(-source,r);
            check(forward>=.620 && forward<=.720 && std::abs(forward-.68)<1e-9 &&
                  reverse == -forward, "1N4448 pair voltage at 5 mA");
        }
    }

    // ---- 1. Calibration anchor from the manual ----
    // Notes 7: input 8 mV at 1 kHz (TP1), drive channel, GAIN 1, all else 5, reverb 1.
    // CP1 reads 4.5 V AC to ground (TP21).
    {
        Settings s;
        s.drive = true;
        s.gain = 1.0;
        s.volumeD = 5.0;
        s.trebleD = 5.0;
        s.midD = 5.0;
        s.bassD = 5.0;
        s.reverb = 1.0;
        s.cabinet = false;  // cabinet EQ shifts level; the anchor is at the terminals
        const Measure m = runSine(s, fs, 1000.0, 0.008 * std::sqrt(2.0));
        const double volts = m.rms * rock700::config::kSpeakerFullScale;
        std::printf("      anchor CP1-CP2 RMS = %.3f V (TP21 nominal 4.5 V to ground)\n", volts);
        check(m.finite, "anchor: output finite");
        constexpr double expected = 4.5*8/8.22; // R98 in the return
        check(std::abs(volts/expected-1) < .05, "anchor: differential speaker voltage within 5%");
    }

    // SPICE references from tools/check_front.py. Includes C4 with
    // both branches connected and the untrimmed U1B output.
    {
        rock700::InputCoupling split;
        rock700::NormalVolume volume;
        split.prepare(fs);
        volume.prepare(fs);
        double sum=0, dc=0;
        for (int i=0; i<fs; ++i) {
            double drive,tp4;
            const double normal=split.process(.0316*std::sqrt(2.)*std::sin(2*rock700::design::kPi*1000*i/fs),drive);
            volume.process(normal,tp4);
            if (i>=fs/2) sum+=tp4*tp4;
        }
        check(std::abs(std::sqrt(2*sum/fs)/.008733499-1)<.001,"nominal TP4 versus ngspice before trim");
        split.reset();
        for (int i=0; i<fs*8; ++i) {
            double drive;
            const double normal=split.process(1.,drive);
            if (i>7*fs) dc=std::max(dc,std::abs(drive)+std::abs(normal));
        }
        check(dc<.001,"shared C4 rejects DC in both branches");
    }
    for (auto point : {std::pair<double,double>{1.,4.528917},{4.,11.454820},{10.,12.592489}}) {
        rock700::TriodeStage tube;
        tube.prepare(fs);
        double sum=0;
        for (int i=0; i<3840; ++i) {
            const double y=tube.process(point.first*std::sin(2*rock700::design::kPi*i/192));
            if (i>=3456) sum+=y*y;
        }
        check(std::abs(std::sqrt(sum/384)/point.second-1)<.002,"V1 and C20 transient versus ngspice");
    }
    {
        Channel amp;
        Settings s;
        s.normalSensitivity=1;
        s.volumeN=s.trebleN=s.bassN=s.midN=10;
        s.cabinet=false;
        s.reverb=0;
        amp.prepare(fs);
        amp.setSettings(s);
        double peak=0, tail=0;
        for (int i=0; i<fs; ++i) {
            rock700::TestPoints t{};
            amp.process(i<fs/4 ? std::sin(2*rock700::design::kPi*i/192) : 0.,&t);
            peak=std::max(peak,std::abs(t.tp10));
            if (i>fs*.9) tail=std::max(tail,std::abs(t.tp10));
        }
        check(peak==rock700::TL072Output::swing && tail<.02,"U4B clips and recovers");
    }

    // U4A dry path. Compare with the continuous-time circuit at the
    // bilinear-warped frequency, including the low and high roll-offs.
    for (double hz : {20.,1000.,15000.}) {
        Channel ch;
        Settings s;
        s.normalSensitivity=1;
        s.reverb=0;
        s.cabinet=false;
        ch.prepare(fs);
        ch.setSettings(s);
        double in=0, out=0;
        for (int i=0; i<fs; ++i) {
            rock700::TestPoints t{};
            ch.process(.001*std::sin(2*rock700::design::kPi*hz*i/fs),&t);
            if (i>=fs/2) { in+=t.tp10*t.tp10; out+=t.tp15*t.tp15; }
        }
        const double w=2*fs*std::tan(rock700::design::kPi*hz/fs);
        const double expected=(470./220.)/std::hypot(1.,1/(w*220e3*33e-9))
                                           /std::hypot(1.,w*470e3*22e-12);
        check(std::abs(std::sqrt(out/in)/expected-1)<.001,"U4A C39 and C40 response");
    }

    // AC probes with schematic note 7 settings. Run at 4x host rate.
    for (double rate : {176400., 192000., 384000.}) {
        Channel ch;
        Settings s;
        s.drive = true;
        s.gain = s.reverb = 1;
        s.normalSensitivity = 1;
        s.cabinet = false;
        ch.prepare(rate);
        ch.setSettings(s);
        const int n = static_cast<int>(rate / 5);
        double sq[11]{}, recoverySq = 0;
        bool terminals = true;
        // Allow the tank to build up before measuring its return.
        for (int i = 0; i < 12*n; ++i) {
            rock700::TestPoints t{};
            ch.process(0.008 * std::sqrt(2.) * std::sin(2 * rock700::design::kPi * 1000 * i / rate), &t);
            if (i < 11*n) continue;
            const double v[]{t.tp2,t.tp3,t.tp5,t.tp8,t.tp9,t.tp10,t.tp13,t.tp15,t.tp18,t.tp21,t.tp4};
            terminals &= std::abs(t.tp21-t.cp2-t.speaker)<1e-12
                      && std::abs(t.cp2-.22*t.speaker/8)<1e-12;
            for (int j = 0; j < 11; ++j) sq[j] += v[j]*v[j];
            recoverySq += t.tp14*t.tp14;
        }
        const double targets[]{.032,.300,1.05,6.5,1.7,.09,1.2,.2,4.8,4.5,.0075};
        check(terminals,"CP1, CP2 and load voltage obey R98");
        bool ok = true;
        std::printf("      %.0f Hz host, TP2/3/5/8/9/10/13/15/18/21/4 RMS:", rate/4);
        for (int j = 0; j < 11; ++j) {
            const double rms = std::sqrt(sq[j]/n);
            std::printf(" %.4f", rms);
            ok &= std::abs(rms/targets[j]-1) < .05;
        }
        std::puts("");
        check(ok, "AC calibration within 5 percent");
        const double recovery = std::sqrt(recoverySq/n);
        std::printf("      TP14 recovery %.2f mV RMS minimum 10 mV\n",1000*recovery);
        check(recovery>=.010, "TP14 spring recovery above service minimum");
    }

    {
        rock700::TriodeStage a, b;
        a.prepare(fs);
        b.prepare(fs);
        double linear = 0, driven = 0, mismatch = 0;
        for (int i = 0; i < 19200; ++i) {
            const double x = std::sin(2 * rock700::design::kPi * 1000 * i / fs);
            const double y = a.process(x);
            const double z = b.process(-10*x);
            if (i >= 9600) {
                linear += y*y;
                driven += z*z;
            }
        }
        check(driven > linear && driven < 9*linear, "V1/U3B compresses large signals");
        a.reset();
        b.reset();
        for (int i = 0; i < 1000; ++i)
            mismatch += std::abs(a.process(i*.01) + b.process(-i*.01));
        check(mismatch < 1e-9, "opposed matched sections clip symmetrically after reset");
    }

    // ---- 2. Stability at extremes (no NaN, bounded output) ----
    {
        Settings s;
        s.drive = true;
        s.gain = 10.0;
        s.volumeD = 10.0;
        s.trebleD = 10.0;
        s.midD = 0.0;
        s.bassD = 10.0;
        s.reverb = 10.0;
        const Measure m = runSine(s, fs, 220.0, 1.0);
        std::printf("      drive max: rms=%.3f peak=%.3f\n", m.rms, m.peak);
        check(m.finite, "drive max: finite");
        // Cab boost and reverb can overshoot 1.0; the plugin output trim handles that.
        check(m.peak < 2.0, "drive max: peak below 2.0 (digital, before output trim)");
    }
    {
        Settings s;
        s.drive = false;
        s.volumeN = 10.0;
        s.trebleN = 10.0;
        s.midN = 10.0;
        s.bassN = 10.0;
        s.reverb = 10.0;
        const Measure m = runSine(s, fs, 110.0, 1.0);
        std::printf("      normal max: rms=%.3f peak=%.3f\n", m.rms, m.peak);
        check(m.finite, "normal max: finite");
        check(m.peak < 2.0, "normal max: peak below 2.0 (digital, before output trim)");
    }

    // ---- 3. Drive really clips, Normal is cleaner ----
    {
        Settings lo, hi;
        lo.drive = hi.drive = true;
        lo.gain = 1.0;
        hi.gain = 9.0;
        lo.cabinet = hi.cabinet = false;
        const Measure a = runSine(lo, fs, 1000.0, 0.002);
        const Measure b = runSine(hi, fs, 1000.0, 0.002);
        std::printf("      drive gain 1 vs 9 (2 mV in): rms %.4f vs %.4f\n", a.rms, b.rms);
        check(b.rms > a.rms, "drive: more gain gives more output");
    }

    // Small-signal reference from complex impedances of R22-R30/C12-C18.
    for (double rate : {176400.,192000.,384000.}) {
        struct Point { double hz,knob,u2a,u2b; };
        const Point points[] = {
            {80,1,1.618659,5.538978}, {250,3,4.266244,16.267256},
            {1000,1,9.643674,32.898521}, {1000,5,12.215219,56.975501},
            {1000,10,18.337349,975.526244}, {3000,7,13.628902,87.879252},
            {8000,10,5.853113,233.537699}
        };
        rock700::DrivePreamp amp;
        amp.prepare(rate);
        const int n = static_cast<int>(rate/10);
        double worst = 0;
        bool valid = true;
        for (auto p : points) {
            amp.setGain(p.knob);
            amp.reset();
            double aa = 0, bb = 0;
            for (int i=0; i<3*n; ++i) {
                double a;
                const double b = amp.process(.0001*std::sin(2*rock700::design::kPi*p.hz*i/rate),a);
                if (i>=2*n) { aa += a*a; bb += b*b; }
            }
            for (double ratio : {std::sqrt(2*aa/n)*1e4/p.u2a, std::sqrt(2*bb/n)*1e4/p.u2b}) {
                valid &= std::isfinite(ratio);
                worst = std::max(worst,std::abs(20*std::log10(ratio)));
            }
        }
        std::printf("      U2A/B %.0f Hz max error %.3f dB\n",rate/4,worst);
        check(valid && worst<.2,"gain network versus AC calculation");

        // Overdrive both stages and verify charge recovery after silence.
        double peakA=0, peakB=0, tail=0;
        for (int i=0; i<6*n; ++i) {
            double a;
            const double b = amp.process(i<n ? 2*std::sin(2*rock700::design::kPi*500*i/rate) : 0,a);
            peakA=std::max(peakA,std::abs(a));
            peakB=std::max(peakB,std::abs(b));
            if (i>=5*n) tail+=a*a+b*b;
        }
        check(peakA==13.5 && peakB==13.5 && tail/n<1e-10, "U2A/B saturation and recovery");
        rock700::PowerStage power;
        power.prepare(rate);
        power.process(10,22.5,33);
        check(std::abs(power.driverVoltage()*rate-2e6)<.01, "MC1436 slew at TP18");
        power.reset();
        check(power.process(0,22.5,33)==0, "power stage reset");
    }

    // Map onset of limiting at TP5 independently of downstream tube clipping.
    for (double knob : {1.,5.,10.}) {
        double previous = 0;
        bool ok = true;
        for (double mv : {2.,8.,30.,100.}) {
            rock700::DrivePreamp amp;
            amp.prepare(fs);
            rock700::InputStage input;
            input.prepare(fs);
            amp.setGain(knob);
            double sum = 0;
            int limited = 0;
            constexpr int n = 19200;
            for (int i = 0; i < 3*n; ++i) {
                double tp3;
                const double x = mv*.001*std::sqrt(2.)*std::sin(2*rock700::design::kPi*i/192);
                const double y = amp.process(input.process(x),tp3);
                if (i>=2*n) {
                    sum += y*y;
                    if (std::abs(y)>=13.5) ++limited;
                }
            }
            const double rms = std::sqrt(sum/n);
            std::printf("      Gain %.0f, %.0f mV RMS in: TP5 %.3f V RMS, %.1f%% limited\n",
                        knob,mv,rms,100.*limited/n);
            ok &= rms>=previous && rms<=13.5;
            if (mv==8) ok &= (knob==10 ? limited>0 : limited==0);
            previous = rms;
        }
        check(ok,"U2B input level sweep");
    }

    // ---- 4. Tone controls move the level in the expected direction ----
    {
        Settings centre, bassUp;
        centre.drive = bassUp.drive = false;
        centre.cabinet = bassUp.cabinet = false;
        bassUp.bassN = 10.0;
        // Small level so the Normal channel stays out of the power-amp limit.
        const Measure f100 = runSine(centre, fs, 100.0, 0.002);
        const Measure b100 = runSine(bassUp, fs, 100.0, 0.002);
        const Measure f5k = runSine(centre, fs, 5000.0, 0.002);
        const Measure b5k = runSine(bassUp, fs, 5000.0, 0.002);
        std::printf("      bass max: 100 Hz x%.2f, 5 kHz x%.2f\n",
                    b100.rms / f100.rms, b5k.rms / f5k.rms);
        check(b100.rms > f100.rms * 1.5, "bass max boosts 100 Hz");
        check(std::fabs(b5k.rms / f5k.rms - 1.0) < 0.15, "bass max leaves 5 kHz alone");
    }

    // Independent continuous-frequency nodal solutions with Zc = 1/(j*w*C).
    // Magnitudes before/after Normal volume and before/after Drive EQ.
    // Includes the six panel settings, single-control sweeps and endpoints.
    for (double rate : {176400., 192000., 384000.}) {
        struct Point { double hz, bass, mid, treble, volume, expected[4]; };
        const Point points[] = {
            {80, 1, 5, 5, 5, 0.0249971442, 0.176434337, 0.381248257, 0.0111717676},
            {100, 10, 5, 5, 5, 0.246011525, 1.73725118, 0.35689225, 0.143032129},
            {500, 5, 1, 5, 5, 0.0525873123, 0.38004567, 0.122697904, 0.0126467959},
            {1000, 5, 10, 5, 5, 0.0868818078, 0.668989613, 0.32486903, 0.0171989487},
            {3000, 5, 5, 1, 5, 0.0270580108, 0.291251049, 0.416563232, 0.0233045654},
            {8000, 5, 5, 10, 5, 0.426433774, 5.79665239, 0.506974493, 0.300862437},
            {1000, 5, 5, 5, 5, 0.0326808915, 0.251642749, 0.261538462, 0.0138461538},
            {2000, 0, 0, 0, 10, 0.0121790935, 0.337189108, 0.414946734, 0.0160432911},
            {4000, 10, 10, 10, 10, 0.245182477, 6.16415646, 0.566520364, 0.202311506},
            {150, 5, 5, 8, 3, 0.121776232, 0.651220171, 0.186451863, 0.0436116788},
            {800, 5, 9, 7, 3, 0.0692493327, 0.410559097, 0.182248687, 0.0101922082},
            {1250, 5, 10, 6, 3, 0.0844946689, 0.563045947, 0.201671374, 0.0125370878},
            {400, 4, 8, 6, 3, 0.0858693764, 0.470987719, 0.172976301, 0.0208300815},
            {900, 4, 7, 6, 3, 0.049231941, 0.299067978, 0.174665732, 0.010537733},
            {2200, 5, 3, 4, 3, 0.019440392, 0.165838071, 0.201187203, 0.0177500321},
        };
        rock700::NormalTone normal;
        rock700::NormalVolume volume;
        rock700::DriveTone drive;
        normal.prepare(rate);
        volume.prepare(rate);
        drive.prepare(rate);
        double worst = 0;
        bool valid = true;
        for (auto p : points) {
            normal.setControls(p.bass,p.mid,p.treble);
            volume.setVolume(p.volume);
            drive.setControls(p.bass,p.mid,p.treble,p.volume);
            normal.reset();
            volume.reset();
            drive.reset();
            double energy[4]{};
            const int n = static_cast<int>(rate/10);
            for (int i = 0; i < 3*n; ++i) {
                const double x = std::sin(2 * rock700::design::kPi * p.hz * i / rate);
                const double a = normal.process(x);
                double tp4;
                const double b = volume.process(a,tp4);
                const double c = drive.processBody(x);
                const double d = drive.processEq(c);
                if (i >= 2*n) {
                    const double y[] = {a,b,c,d};
                    for (int k=0; k<4; ++k) energy[k] += y[k]*y[k];
                }
            }
            for (int k=0; k<4; ++k) {
                const double error = 20*std::log10(std::sqrt(2*energy[k]/n)/p.expected[k]);
                valid &= std::isfinite(error);
                worst = std::max(worst,std::abs(error));
            }
        }
        std::printf("      tone networks at %.0f Hz host: max error %.3f dB\n",rate/4,worst);
        check(valid && worst < .5, "RC network magnitudes versus continuous AC reference");
        volume.setVolume(0);
        drive.setControls(5,5,5,0);
        double tp4;
        check(volume.process(1,tp4)==0 && drive.processBody(1)==0, "volume zero mutes both paths");
    }

    {
        Channel channel;
        channel.prepare(fs);
        Settings s;
        s.cabinet = false;
        s.reverb = 0;
        s.normalSensitivity=1.; // actual J1 service voltage
        channel.setSettings(s);
        double sum = 0;
        for (int i=0; i<96000; ++i) {
            rock700::TestPoints t{};
            channel.process(.008*std::sqrt(2.)*std::sin(2*rock700::design::kPi*i/192),&t);
            if (i>=48000) sum += t.tp4*t.tp4;
        }
        const double mv = 1000*std::sqrt(sum/48000);
        std::printf("      Normal TP4: %.3f mV RMS (drawing 7.5 mV)\n",mv);
        check(std::abs(mv-7.5)<.02, "TP4 agrees with service voltage on Normal");

        bool stable = true;
        for (int block=0; block<512; ++block) {
            s.drive = (block & 16) != 0;
            s.volumeN = s.volumeD = (block & 1) ? 10 : 0;
            s.midN = s.midD = (block & 2) ? 10 : 0;
            s.bassN = s.bassD = (block & 4) ? 10 : 0;
            s.trebleN = s.trebleD = (block & 8) ? 10 : 0;
            channel.setSettings(s);
            for (int j=0; j<128; ++j) {
                rock700::TestPoints t{};
                const double y = channel.process(.01*std::sin(.036*(128*block+j)),&t);
                stable &= std::isfinite(y) && std::abs(t.tp4)<100 && std::abs(t.tp9)<100;
            }
        }
        check(stable, "tone and volume changes remain bounded across channel switches");
    }

    // ---- 5. Reverb adds a tail after a click ----
    {
        Settings s;
        s.drive = false;
        s.cabinet = false;
        s.reverb = 10.0;
        Channel ch;
        ch.prepare(fs);
        ch.setSettings(s);
        double tail = 0.0;
        for (int i = 0; i < static_cast<int>(fs * 0.5); ++i) {
            const double x = (i == 100) ? 0.5 : 0.0;
            const double y = ch.process(x);
            if (i > static_cast<int>(fs * 0.15)) tail += y * y;
        }
        std::printf("      reverb tail energy (after 150 ms) = %.6f\n", tail);
        check(tail > 1e-8, "reverb: audible tail after a click");
    }

    // Compare integrated impulse energy one second apart.
    for (double rate : {176400., 192000., 384000.}) {
        rock700::SpringReverb spring;
        spring.prepare(rate);
        double early = 0, late = 0;
        int first = -1;
        for (int i = 0; i < 1.8 * rate; ++i) {
            const double y = spring.process(i==0 ? 1.0 : 0.0);
            if (first<0 && std::abs(y)>1e-12) first=i;
            if (i >= .4*rate && i < .8*rate) early += y*y;
            if (i >= 1.4*rate) late += y*y;
        }
        check(std::abs(first/rate-.0267)<2/rate,"first mechanical arrival");
        spring.reset();
        bool silent = true;
        for (int i=0; i<.1*rate; ++i) silent &= spring.process(0)==0;
        check(silent, "reset clears stored spring energy");
        const double decay = 6.0 / std::log10(early/late);
        std::printf("      reverb effective decay %.2f s\n",decay);
        check(decay > 1.75 && decay < 3.0, "medium spring decay");
    }

    const double kPi = 3.14159265358979323846;

    // The tank is on the common return. Channel changes must not cut its tail.
    {
        Channel a,b;
        a.prepare(fs);
        b.prepare(fs);
        Settings s;
        s.cabinet=false;
        s.reverb=10;
        a.setSettings(s);
        b.setSettings(s);
        double tail=0, delta=0;
        for(int i=0; i<fs*.6; ++i) {
            if(i==static_cast<int>(fs*.2)) { s.drive=true; b.setSettings(s); }
            const double x = i==0 ? .2 : 0.;
            const double y = a.process(x);
            const double z = b.process(x);
            if(i>=fs*.25) { tail+=z*z; delta+=(y-z)*(y-z); }
        }
        check(tail>1e-12 && delta<tail*.001,"reverb survives channel switch");
    }

    // Compare the optimized knee to the original analytic curve, on
    // both polarities and on each side of the reciprocal lookup boundary.
    {
        double worst=0;
        for (int i=-120000; i<=120000; ++i) {
            const double u=i/10000.;
            const double exact=u/std::pow(1+std::pow(u,6),1./6);
            const double actual=rock700::powerAmpLimit(u,1,1);
            worst=std::max(worst,std::abs(actual-exact));
        }
        std::printf("      limiter max error %.3g of rail\n",worst);
        check(worst<2e-8,"optimized power knee matches reference");
    }

    // Exercise both protection branches under a synthetic low impedance.
    {
        struct LowLoad : rock700::EightOhmLoad {
            double impedanceStep() const noexcept { return 4.; }
        };
        rock700::OutputStage<LowLoad> stage;
        stage.prepare(fs);
        double maximum=0, minimum=0;
        bool valid=true;
        for (int i=0; i<1920; ++i) {
            const double v=stage.process(5*std::sin(2*kPi*i/192),22.5,33);
            maximum=std::max(maximum,stage.current());
            minimum=std::min(minimum,stage.current());
            valid &= std::abs(v-4*stage.current())<1e-10;
        }
        check(valid && maximum==stage.currentLimit && minimum==-stage.currentLimit,
              "Q5/Q6 current clamps on both half cycles");
    }

    // ---- 6. Power amp: 65 W into 8 ohm at 5% THD ----
    // Set total RMS power including harmonics, then measure H2-H10.
    {
        const double g = rock700::config::kPowerGain;
        const double r = rock700::config::kPowerRail;
        constexpr int N = 1920; // ten periods at 192 kHz
        auto harmonicAmps = [&](double a, std::vector<double>& amps) {
            std::vector<double> y(N);
            double sum = 0;
            rock700::PowerStage stage;
            stage.prepare(fs);
            for (int i = 0; i < N; ++i) {
                y[i] = stage.process(a * std::sin(2.0 * kPi * 1000.0 * i / fs), g, r);
                sum += y[i]*y[i];
            }
            amps.assign(11, 0.0);
            for (int k = 1; k <= 10; ++k) {
                double sc = 0.0, ss = 0.0;
                for (int i = 0; i < N; ++i) {
                    const double ph = 2.0 * kPi * k * 1000.0 * i / fs;
                    sc += y[i] * std::cos(ph);
                    ss += y[i] * std::sin(ph);
                }
                amps[k] = 2.0 / N * std::sqrt(sc * sc + ss * ss);
            }
            return sum / (N * 8.0);
        };
        double previousTHD = 0;
        for (double target : {16.25, 32.5, 65.}) {
            double lo = 0.1, hi = 10.0;
            std::vector<double> amps;
            for (int it = 0; it < 40; ++it) {
                const double mid = 0.5 * (lo + hi);
                if (harmonicAmps(mid, amps) < target) lo = mid; else hi = mid;
            }
            const double watts = harmonicAmps(0.5 * (lo + hi), amps);
            double harmSq = 0.0;
            for (int k = 2; k <= 10; ++k) harmSq += amps[k] * amps[k];
            const double thd = std::sqrt(harmSq) / amps[1];
            std::printf("      %.2f W point: fundamental %.2f V peak, THD %.3f%%\n",
                        watts, amps[1], thd * 100.0);
            check(std::abs(watts-target)<.001 && thd>previousTHD,"resistive power and rising THD");
            if (target==65.) check(thd>.04 && thd<.06,"power: THD 4..6% at 65 W (spec 5%)");
            previousTHD = thd;
        }
    }

    // Same 1 kHz TP15 burst and 40 ms windows as tools/check_power.py.
    for (double rate : {176400.,192000.,384000.}) {
        double previous=100;
        for (double r : {.60,.78,1.10}) {
            rock700::PowerStage stage;
            stage.prepare(rate);
            double rails[3][2]{}, power=0;
            const int count=int(.04*rate);
            for (int i=0;i<int(.32*rate);++i) {
                const double t=i/rate;
                const double env=std::clamp(1000*std::min(t-.100,.220-t),0.,1.);
                const double v=stage.process(env*1.5*std::sin(2*kPi*1000*t),
                    rock700::config::kPowerGain,rock700::config::kPowerRail,r);
                for (int n=0;n<3;++n) {
                    const int start=int(rate*(60+110*n)/1000);
                    if (i<start || i>=start+count) continue;
                    rails[n][0]+=stage.supplyVoltage(true)/count;
                    rails[n][1]+=stage.supplyVoltage(false)/count;
                    if (n==1) power+=v*v/(8*count);
                }
            }
            bool ok=power<previous && power>40;
            previous=power;
            for (int j=0;j<2;++j)
                ok &= rails[0][j]-rails[1][j]>2 && std::abs(rails[2][j]-rails[0][j])<.25;
            if (r==.78) {
                std::printf("      Sag %.0f Hz, idle +%.2f/-%.2f loaded +%.2f/-%.2f, %.2f W\n",
                    rate/4,rails[0][0],rails[0][1],rails[1][0],rails[1][1],power);
                ok &= std::abs(rails[1][0]-35.184)<1 && std::abs(rails[1][1]-35.537)<1;
            }
            check(ok,"Power Sag strength, recovery and nominal rail comparison");
        }
    }

    // Small-signal load measurements: AC reference from complex component
    // impedances, before the cabinet, without acoustic or microphone filters.
    for (double rate : {176400.,192000.,384000.}) {
        struct Point { double f, z, db; };
        constexpr Point points[] = {
            {40,8.4995,-1.929}, {80,18.8358,4.2564}, {94,37.5049,7.7711},
            {99,41.8557,8.6097}, {220,8.28245,.03772}, {1000,12.7381,3.11845},
            {4000,21.1218,6.60745}, {8000,31.7515,9.11698}
        };
        rock700::LoadedPowerStage stage;
        stage.prepare(rate);
        bool ok = true;
        double worst = 0;
        for (auto p : points) {
            stage.reset();
            double xx=0, vv=0, ii=0, vi=0;
            for (int i=0; i<rate; ++i) {
                const double x=.001*std::sin(2*rock700::design::kPi*p.f*i/rate);
                const double v=stage.process(x,22.5,33);
                if (i<rate*.5) continue;
                xx+=x*x;
                vv+=v*v;
                ii+=stage.current()*stage.current();
                vi+=v*stage.current();
            }
            const double z=std::sqrt(vv/ii);
            const double db=10*std::log10(vv/xx)-20*std::log10(22.5);
            worst=std::max(worst,std::abs(db-p.db));
            ok &= vi>0 && std::abs(z/p.z-1)<.01 && std::abs(db-p.db)<.1;
            if (rate==192000) std::printf("      load %.0f Hz: %.3f ohm, %+.3f dB\n",p.f,z,db);
        }
        std::printf("      load %.0f Hz host, max AC error %.4f dB\n",rate/4,worst);
        check(ok,"current feedback and speaker impedance versus AC reference");
        stage.reset();
        double peak=0, tail=0;
        for (int i=0; i<rate; ++i) {
            const double x=i<rate*.25 ? (i%43<17 ? 8. : -8.) : 0.;
            const double v=stage.process(x,22.5,33);
            ok &= std::isfinite(v) && std::abs(stage.driverVoltage())<35
               && std::abs(stage.current())<=rock700::LoadedPowerStage::currentLimit;
            peak=std::max(peak,std::abs(v));
            if (i>rate*.9) tail+=v*v;
        }
        std::printf("      reactive load peak %.3f V, residual %.3g\n",peak,tail);
        check(ok && peak<40 && peak>20 && tail<1e-8,"reactive overload recovery");
    }

    // During automation both paths retain state. Verify the complete
    // transition against independently running fixed-load channels.
    {
        Channel switched, resistor, speaker;
        for (auto* c : {&switched,&resistor,&speaker}) c->prepare(fs);
        Settings s;
        s.reverb=0;
        s.cabinet=false;
        switched.setSettings(s);
        resistor.setSettings(s);
        s.reactiveLoad=true;
        speaker.setSettings(s);
        double delta=0;
        for (int i=0; i<24000; ++i) {
            if (i==8000 || i==16000) {
                s.reactiveLoad=i==8000;
                switched.setSettings(s);
            }
            const double x=.008*std::sin(2*rock700::design::kPi*99*i/fs);
            const double a=resistor.process(x), b=speaker.process(x);
            const double t=std::clamp((i<16000 ? i-7999 : 19839-i)/3840.,0.,1.);
            const double y=switched.process(x);
            delta=std::max(delta,std::abs(y-(a+t*(b-a))));
        }
        std::printf("      load switch maximum deviation %.6f\n",delta);
        check(delta<.01,"20 ms load switch through DC blocker");
    }

    // ---- 6b. Clean channel at the nominal input (100 mV, spec) ----
    // Normal channel, cabinet off, no reverb, 1 kHz sine. The clean channel must
    // stay clean at moderate volume and reach about rated power only at Volume 10.
    {
        struct Clean { double watts; double thd; };
        auto cleanAt = [&](double volume, double amp) {
            Settings s;
            s.drive = false;
            s.cabinet = false;
            s.reverb = 0.0;
            s.normalSensitivity = 1.; // electrical J1 calibration
            s.volumeN = volume;
            Channel ch;
            ch.prepare(fs);
            ch.setSettings(s);
            const int skip = static_cast<int>(fs * 0.4);  // whole cycles of 1 kHz
            const int n = static_cast<int>(fs);            // 1 s
            std::vector<double> y;
            y.reserve(n);
            for (int i = 0; i < skip + n; ++i) {
                const double out = ch.process(amp * std::sin(2.0 * kPi * 1000.0 * i / fs));
                if (i >= skip) y.push_back(out * rock700::config::kSpeakerFullScale);
            }
            auto harm = [&](int k) {
                double sc = 0.0, ss = 0.0;
                for (int i = 0; i < n; ++i) {
                    const double ph = 2.0 * kPi * k * 1000.0 * i / fs;
                    sc += y[i] * std::cos(ph);
                    ss += y[i] * std::sin(ph);
                }
                return 2.0 / n * std::sqrt(sc * sc + ss * ss);
            };
            const double a1 = harm(1);
            double harmSq = 0.0;
            for (int k = 2; k <= 9; ++k) harmSq += std::pow(harm(k), 2);
            double total = 0;
            for (double sample : y) total += sample * sample;
            return Clean{ total / n / 8.0, std::sqrt(harmSq) / a1 };
        };
        const Clean v7 = cleanAt(7.0, 0.1);
        const Clean v10 = cleanAt(10.0, 0.1);
        std::printf("      100 mV peak: vol 7 = %.1f W THD %.2f%%, vol 10 = %.1f W THD %.2f%%\n",
                    v7.watts, 100.0 * v7.thd, v10.watts, 100.0 * v10.thd);
        check(v7.thd < 0.01, "clean: THD under 1% at Volume 7 with 100 mV peak in");
        check(v10.watts > 50.0 && v10.watts < 75.0, "clean: about rated power (50..75 W) at Volume 10 with 100 mV peak in");
    }

    // KVMetal 12-75 SPL trace from the datasheet, relative to 1 kHz.
    for (double rate : {176400., 192000., 384000.}) {
        auto response = [rate](double hz, bool boxed) {
            rock700::Cabinet cab;
            cab.prepare(rate);
            double in = 0, out = 0;
            for (int i = 0; i < rate * .4; ++i) {
                const double x = std::sin(2 * rock700::design::kPi * hz * i / rate);
                const double y = boxed ? cab.process(x) : cab.processSpeaker(x);
                if (i >= rate * .2) { in += x*x; out += y*y; }
            }
            return 10 * std::log10(out/in);
        };
        const double trace[][2] = {
            {40.04,80.86}, {80.15,92.37}, {95.33,94.21}, {160.18,96.44},
            {321.42,94.93}, {643.46,96.99}, {910.47,100.95}, {1532.19,98.37},
            {2167.97,108.60}, {3069.69,106.78}, {4343.46,90.41},
            {6145.02,86.22}, {8694.17,82.43}, {10342.49,73.65}
        };
        double worst = 0;
        for (const auto& point : trace) {
            const double error = response(point[0],false) + 101.585 - point[1];
            worst = std::max(worst, std::abs(error));
        }
        std::printf("      KVMetal 12-75 at %.0f Hz host, max error %.2f dB\n",rate/4,worst);
        check(worst < 1.5, "KVMetal 12-75 baffle response");
        check(response(60,true) < response(60,false)-2 &&
              response(140,true) > response(140,false)+.5, "semi-open bass contour");
        check(std::abs(response(1000,true)) < .1, "cabinet unity near 1 kHz");
    }
    {
        Settings on, off;
        on.reverb = off.reverb = 0;
        off.cabinet = false;
        for (double hz : {60.,1000.,2200.,6000.}) {
            const double db = 20 * std::log10(runSine(on,fs,hz,.002).rms /
                                              runSine(off,fs,hz,.002).rms);
            std::printf("      cabinet %.0f Hz: %.2f dB\n",hz,db);
            const double target = hz==60 ? -16.5 : hz==1000 ? 0 : hz==2200 ? 7.4 : -15;
            check(std::abs(db-target)<1.5, "cabinet versus bypass");
        }
    }

    // ---- 8. Init preset and presets ----
    {
        const rock700::Settings init = rock700::presets()[0].settings;
        check(init.volumeN == 5 && init.trebleN == 5 && init.midN == 5 && init.bassN == 5 &&
                  init.gain == 5 && init.volumeD == 5 && init.trebleD == 5 &&
                  init.midD == 5 && init.bassD == 5 && init.reverb == 5 && !init.drive,
              "preset: Init has every knob at 12 o'clock (5), Normal selected");
        const rock700::Settings def;
        check(def.reverb == 5 && def.gain == 5 && def.volumeN == 5,
              "defaults match Init");
        const double expected[][6] = {
            {3,7,9,5,3,1}, {7,6,10,5,3,3}, {7,6,8,4,3,3},
            {4,6,7,4,3,3}, {10,4,3,5,3,2}
        };
        const auto& spot = rock700::presets().at(1).settings;
        check(!spot.drive && spot.volumeN==3 && spot.trebleN==8 && spot.midN==5 &&
              spot.bassN==5 && spot.reverb==1, "Spotless panel");
        for (int i = 0; i < 5; ++i) {
            const auto& p = rock700::presets().at(i+2);
            const auto& s = p.settings;
            const auto& e = expected[i];
            check(s.drive && s.gain==e[0] && s.trebleD==e[1] && s.midD==e[2] &&
                  s.bassD==e[3] && s.volumeD==e[4] && s.reverb==e[5], p.name);
        }
        bool allFinite = true;
        for (const auto& p : rock700::presets()) {
            const Measure m = runSine(p.settings, fs, 330.0, 0.01, 0.5, 0.2);
            allFinite = allFinite && m.finite;
        }
        check(allFinite, "presets: every preset runs with finite output");
    }

    std::printf("\n%s (%d failure(s))\n", g_failures ? "FAILED" : "ALL PASSED", g_failures);
    return g_failures ? 1 : 0;
}

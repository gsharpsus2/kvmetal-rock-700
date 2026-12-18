#pragma once
#include <cmath>

#include "Biquad.h"
#include "Cabinet.h"
#include "DrivePreamp.h"
#include "InputStage.h"
#include "SpringReverb.h"
#include "PowerAmp.h"
#include "ToneStack.h"
#include "TriodeStage.h"

// Schematic 050377 rev A. Both channels share U1A. The spring return
// joins the dry signal before the power stage and cabinet.
//
// [S] = read from the schematic or the test points in the manual.
// [E] = estimate. Tune [E] values against the manual's test points and by ear.
// See README.md for the full list.

namespace rock700 {

// Front-panel state. Knobs are 0..10, centre 5.
struct Settings {
    bool drive = false;   // DRIVE SELECT: false = Normal, true = Drive
    // Normal channel
    double volumeN = 5.0, trebleN = 5.0, midN = 5.0, bassN = 5.0;
    // Drive channel
    double gain = 5.0, volumeD = 5.0, trebleD = 5.0, midD = 5.0, bassD = 5.0;
    // Shared
    double normalMakeup=1.; // unity for electrical tests
    double normalSensitivity=.02; // digital DI calibration, 1 for service voltage tests
    double returnCalibration = 1.; // unity for electrical tests
    double reverb = 5.0;      // REVERB level (default 5 = "Init", all knobs at 12 o'clock)
    bool separateReverb = false;
    bool powerSagOn = true;   // off: stiff supply at the calibrated rail
    double powerSag=1.5;      // ohms per half winding, 0.5 to 1.5
    bool reactiveLoad = false; // independent of microphone and acoustic bypass
    double loadAmount = 1.;   // 0 = 8 ohm resistor, 1 = full speaker load
    bool cabinet = true;      // cabinet simulation on/off
};

namespace config {

// Ratios at 1 kHz, not broadband gains of individual op-amps.
constexpr double kDry = 470./220.; // R79/R78
constexpr double kWet = 470./2000.; // R79/(R76+R77)

// U4B summing amplifier, R56 / (R20+R21). Digital Normal sensitivity
// is set independently of Drive so hot DI bass does not hit the rails.
constexpr double kNormalGain = 470./182.;
// Split the existing Normal trim across U1B and the mixer. Service note 7
// gives 7.5 mV at TP4 versus 8.738 mV with nominal parts at 1 kHz.
// Preserve the total small-signal gain and change the actual U1B drive.
constexpr double kU1BTrim = 7.5/8.738;
constexpr double kNormalCalibration = .76/kU1BTrim;

// --- Power amp: TIP142/TIP147 output, rails +/-40 V, 65 W into 8 ohm ---
// Anchor the driver at TP18/TP15. CP1 follows through R96 or R97.
constexpr double kPowerGain = (4.8/.2)/(1+.47/8.22);
constexpr double kPowerRail = 33.0*(8.22/8);     // [E] 65 W into 8 ohm at ~5% THD with the knee in PowerAmp.h (tests/test_dsp.cpp)
constexpr double kSpeakerFullScale = 80.0;  // digital 1.0 = 80 V at the speaker (headroom; output trim sets the level)

}  // namespace config


struct TestPoints { double tp2, tp3, tp4, tp5, tp8, tp9, tp10, tp13, tp14, tp15, tp18, tp21, cp2, speaker; };

// C4 sees both branches even when one channel is muted by the JFETs.
// Nodes 0..4 are the Normal stack, 5..7 the Drive filter and 8 the split.
class InputCoupling {
    using Network = RcNetwork<9,7,2>;
    Network network_;
    double fs_=0, b_=-1, m_=-1, t_=-1;
public:
    void prepare(double fs) { fs_=fs; b_=-1; setControls(5,5,5,0); reset(); }
    void reset() noexcept { network_.reset(); }
    void setControls(double b, double m, double t, int samples) {
        if (b==b_ && m==m_ && t==t_) return;
        b_=b; m_=m; t_=t;
        Network::Circuit n(fs_);
        n.c(-1,8,22e-6);
        NormalTone::stamp(n,8,b,m,t);
        DrivePreamp::stampInput(n,8,5);
        network_.configure(n,4,samples,false,7);
    }
    double process(double tp2, double& drive) noexcept {
        return network_.process(tp2,&drive)*(180./202.);
    }
};

class Channel {
public:
    void prepare(double fs) {
        fs_ = fs;
        input_.prepare(fs);
        u4b_.prepare(fs);
        // Feedback C31 across R56 on U4B, common to both channels.
        const double k=2*fs*470e3*68e-12;
        feedbackGain_=1/(1+k);
        feedbackPole_=(k-1)/(k+1);
        dcOut_.setCoeffs(design::highpass(fs, 20.0, 0.707));  // output DC block
        preamp_.prepare(fs);
        tube_.prepare(fs);
        coupling_.prepare(fs);
        normalVolume_.prepare(fs);
        toneD_.prepare(fs);
        // U4B and U4A inversions cancel in the channel polarity convention.
        const double dry = 2*fs*220e3*33e-9; // R78 C39
        dryIn_.setCoeffs(design::normalise(dry,-dry,0,1+dry,1-dry,0));
        const double fb = 2*fs*470e3*22e-12; // R79 C40
        for (auto* path : {&dryFb_, &wetFb_})
            path->setCoeffs(design::normalise(1,1,0,1+fb,1-fb,0));
        // R80 || R81 plus R82. Midband divider included in kPowerGain.
        const double ac = 2*fs*70500*2.2e-6;
        powerIn_.setCoeffs(design::normalise(ac,-ac,0,1+ac,1-ac,0));
        power_.prepare(fs);
        loaded_.prepare(2*fs);
        cab_.prepare(fs);
        reverb_.prepare(fs);
        fadeSamples_=std::max(1,static_cast<int>(.012*fs));
        retune(0);
        reset();
    }

    void reset() noexcept {
        input_.reset();
        u4b_.reset();
        feedbackState_=0;
        normalMakeup_.finish();
        sag_.finish();
        sagMix_.finish();
        dcOut_.reset();
        preamp_.reset();
        tube_.reset();
        coupling_.reset();
        normalVolume_.reset();
        toneD_.reset();
        dryIn_.reset(); dryFb_.reset(); wetFb_.reset(); powerIn_.reset();
        power_.reset();
        loaded_.reset();
        previousInput_ = previousLoaded_ = 0;
        loadMix_ = -1;
        started_=false;
        driveMix_.finish();
        reverbLin_.finish();
        sendMix_.finish();
        cab_.reset();
        reverb_.reset();
    }

    void setSettings(const Settings& s) {
        s_ = s;
        retune(started_ ? fadeSamples_ : 0);
    }

    // Input 1.0 = 1 V at J1. Optional instantaneous probes in volts.
    double process(double x, TestPoints* probe = nullptr, double* send = nullptr) noexcept {
        const double tp2 = input_.process(x);
        double driveInput;
        const double normalInput=coupling_.process(tp2,driveInput);
        double tp3 = 0, tp4 = 0, tp5 = 0, tp8 = 0, tp9 = 0, tp10 = 0;
        started_=true;
        const double normalLevel=normalMakeup_.next();
        const double prev = driveMix_.value();
        const double mix = driveMix_.next();
        // At the start of a fade, discard stale charge only in the
        // dormant preamp. The active preamp and spring keep their state.
        if (mix>0) {
            if (prev==0) { preamp_.reset(); tube_.reset(); toneD_.reset(); }
            tp5 = preamp_.processFiltered(driveInput, tp3);
            tp8 = tube_.process(tp5);
            tp9 = toneD_.processBody(tp8);
            tp10 = mix*toneD_.processEq(tp9);
        }
        if (mix<1 || probe) {
            if (prev==1 && mix<1) { normalVolume_.reset(); }
            tp10 += (1-mix)*normalVolume_.process(normalInput*s_.normalSensitivity*config::kU1BTrim, tp4)
                * config::kNormalGain * config::kNormalCalibration * normalLevel;
        }
        // Clip in electrical volts. The plugin's Normal level compensation
        // belongs outside the TL072 swing and slew calculation.
        const double makeup=1+(normalLevel-1)*(1-mix);
        const double u=tp10*feedbackGain_;
        tp10=makeup*u4b_.process((u+feedbackState_)/makeup); // C31 follows the limited output
        feedbackState_=u+feedbackPole_*tp10;
        // Patched effects loop: TP12 and TP10 have equal nominal levels.
        // R75 and the output trim both follow the continuously excited tank.
        const double wet = reverb_.process(tp10,reverbLin_.next());
        const double spring = wetFb_.process(config::kWet*s_.returnCalibration*wet);
        const double split = sendMix_.next();
        // Wet return before power saturation and speaker, at nominal output scale.
        if (send) *send = split * spring * config::kPowerGain / config::kSpeakerFullScale;
        // Blend at matched levels. Restore the Normal electrical drive
        // before the rail model, compensate before the DC block and IR.
        // Never multiply a decaying Drive cabinet tail by the Normal gain.
        const double tp15 = (dryFb_.process(config::kDry*dryIn_.process(tp10)) + (1.-split)*spring)/makeup;
        const double powerInput = powerIn_.process(tp15);
        const double target = s_.reactiveLoad ? std::clamp(s_.loadAmount,0.,1.) : 0.0;
        if (loadMix_<0) loadMix_=target;
        const double step = 1/(.020*fs_);
        loadMix_ += std::clamp(target-loadMix_,-step,step);
        const double sag=sag_.next(), sagMix=sagMix_.next();
        const double flat = power_.process(powerInput, config::kPowerGain, config::kPowerRail,sag,sagMix);
        // Two substeps for the nonlinear speaker feedback loop. Low-pass
        // with [1,2,1]/4 before decimation, centred half a step behind flat.
        const auto substep = [&](double x) {
            return loaded_.process(x, config::kPowerGain, config::kPowerRail,sag,sagMix);
        };
        const double mid = substep(.5*(previousInput_+powerInput));
        const double end = substep(powerInput);
        const double loaded = .25*(previousLoaded_+2*mid+end);
        previousInput_ = powerInput;
        previousLoaded_ = end;
        const double speaker = flat + loadMix_*(loaded-flat);
        const double cp2 = power_.cp2() + loadMix_*(loaded_.cp2()-power_.cp2());
        const double tp18 = power_.driverVoltage() + loadMix_*(loaded_.driverVoltage()-power_.driverVoltage());
        if (probe) *probe = {tp2, tp3, tp4, tp5, tp8, tp9, tp10, reverb_.driveVoltage(), reverb_.recoveryVoltage(), tp15, tp18, speaker+cp2, cp2, speaker};
        double s = makeup * speaker / config::kSpeakerFullScale;
        if (s_.cabinet) s = cab_.process(s);
        return dcOut_.process(s);
    }

private:
    void retune(int samples) {
        sag_.set(std::clamp(s_.powerSag,.50,1.50),samples);
        sagMix_.set(s_.powerSagOn ? 1. : 0.,samples);
        normalMakeup_.set(s_.normalMakeup,samples);
        sendMix_.set(s_.separateReverb ? 1. : 0., samples);
        driveMix_.set(s_.drive ? 1. : 0.,samples);
        coupling_.setControls(s_.bassN, s_.midN, s_.trebleN,samples);
        toneD_.setControls(s_.bassD, s_.midD, s_.trebleD, s_.volumeD,samples);
        normalVolume_.setVolume(s_.volumeN,samples);
        preamp_.setGain(s_.gain,samples);
        reverbLin_.set(std::clamp(s_.reverb / 10.0,0.,1.),samples); // R75 linear
    }

    double fs_ = 48000.0;
    Settings s_{};
    double feedbackGain_=1, feedbackPole_=0, feedbackState_=0;
    Ramp sag_, sagMix_, normalMakeup_, sendMix_, reverbLin_, driveMix_;
    int fadeSamples_=0;
    bool started_=false;

    InputStage input_;
    TL072Output u4b_;
    Biquad dcOut_, dryIn_, dryFb_, wetFb_, powerIn_;
    DrivePreamp preamp_;
    TriodeStage tube_;
    InputCoupling coupling_;
    NormalVolume normalVolume_;
    DriveTone toneD_;
    PowerStage power_;
    LoadedPowerStage loaded_;
    double previousInput_=0, previousLoaded_=0;
    double loadMix_ = -1;
    Cabinet cab_;
    SpringReverb reverb_;
};

}  // namespace rock700

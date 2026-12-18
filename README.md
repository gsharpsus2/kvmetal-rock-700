# KVMetal Rock 700

A VST3 guitar amp: Normal channel, Tube Drive channel, spring reverb, power
section, a modelled speaker and cabinet, and four slots for your own impulse
responses.

KVMetal Rock 700 is inspired by the schematic of the Fender Roc Pro 700
(drawing 050377 rev A, May 1996). Circuit values, the owner's manual controls
and the test points printed on that schematic were used to build the model.
It is an independent project, not affiliated with or endorsed by the maker of the original amp.

It is **not an exact copy**. Some parts are read from the schematic or are spec
values. Others are estimates, marked `[E]` in the code.

> The original service and owner's manuals are copyrighted and are **not** in
> this repository. Numbers were transcribed for the model.

## Download

Ready builds (Windows x64) are on the GitHub Releases page:

- `KVMetal-Rock-700-VST3-x64.zip`: unzip and copy the `KVMetal Rock 700.vst3`
  folder to `C:\Program Files\Common Files\VST3\`.
- `KVMetal-Rock-700-Standalone-x64.zip`: the standalone app, no DAW needed.

Both are linked with the static MSVC runtime, so the VC++ redistributable is not
needed.

## Build

Requirements: Windows, Visual Studio 2022 Build Tools (C++), CMake 3.22+, Ninja.
JUCE 8.0.9 is cloned into `externals/JUCE`. No impulse files are needed to
build: the cabinet is modelled, and impulse responses are loaded at run time.

```bat
:: from a vcvars64 prompt (VS 2022 BuildTools)
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -S . -B build
cmake --build build --target KVMetalRock700_VST3 KVMetalRock700_Standalone
```

Output: `build/KVMetalRock700_artefacts/Release/VST3/KVMetal Rock 700.vst3`.
Copy it to `C:\Program Files\Common Files\VST3\` to make it visible to hosts.
The standalone app is in `build/KVMetalRock700_artefacts/Release/Standalone/`.

DSP tests (no JUCE, no DAW needed):

```bat
cl /nologo /std:c++17 /EHsc /O2 /I src tests\test_dsp.cpp /Fe:tests\test_dsp.exe
tests\test_dsp.exe
```

## Plugin layout

- **Top bar:** Preset list (Init, Spotless, Shattered Glass, Thick n' Creamy,
  Chunk-i-fied, Austin Blues, Hot Rod).
- **Amp tab:** Normal (Volume, Treble, Mid, Bass), Tube Drive (Gain, Volume, Treble,
  Mid, Bass), Reverb, Drive Select. Only the two channel volumes set level.
  Spring OUTPUT (-60 to +12 dB, minimum mutes) scales only the wet return or separate send. Older Output automation is ignored.
- **Cabinet tab:** CAB SIM on/off, the MIC mixer (built-in speaker and box
  model plus four impulse slots) and Additional (speaker load and power sag,
  each with an on/off switch and an amount knob).

**Init** = every knob at 12 o'clock (value 5), Normal channel selected, reverb at 5.
This is also the default state of a new instance.

## Mono routing

One mono input feeds one mono Amp output. Enable the optional mono Reverb
Send output in the host and turn on Reverb Send on the Amp page to split
the spring return before power saturation and cabinet filtering. Reverb
sets the wet level. At zero it bypasses and clears the tank after a
12 ms ramp. OUTPUT at -60 dB mutes only the return, so the spring still
responds to new notes. Both the internal mix and separate wet output
include +15 dB return calibration after the tank. For an earlier session,
reduce OUTPUT by 15 dB to match its previous wet level where possible.
Without the extra bus the spring stays in the main mix.
The split changes over 12 ms. In REAPER use a four-channel track, map Amp
to track channels 1 and 2, map Reverb Send only to 3, then send mono 3
to the receiving track. Keep the parent mix on 1/2.

## Spec and schematic values

| Item | Value | Source |
|---|---|---|
| Output | 65 W into 8 ohm at 5% THD | Service manual spec |
| Tube | 12AX7A (V1), Drive channel only | Schematic, owner's manual |
| V1 bias references | TP6 +2 V and TP7 -2 V | R35/R36 and R38/R37 |
| Power devices | TIP142 / TIP147, rails +/-40 V | Schematic |
| Reverb | 8EB2C1B | Parts list |
| Factory speaker | 12", 8 ohm, 75 W (part 025923) | Parts list |
| Modelled speaker (KVMetal 12-75) | Independent model fitted to published measurements from the Eminence Legend 1258 datasheet: 12 inch, 8 ohm, 75 W, Fs 94 Hz | Legend_1258.pdf |

## Shared input and component data

InputStage.h solves R3-R8, C2 and C3 around U1A with the jack voltage as
input. Both channels see the same TP2 signal. The computed input impedance
is about 1.985 Mohm at 1 kHz and 0.652 Mohm at 80 Hz. The spec gives >1 Mohm
without a test frequency. These calculations describe the nominal circuit,
not measurements of the amplifier or the interface. Pickup and cable loading
before J1 is outside the model. C1 and R2 belong to the inhibit circuit.

AnalogParts.h uses the TL07xC typical 13.5 V peak swing and 20 V/us slew
from TI tl072.pdf sections 5.8 and 5.9 at +/-15 V. Applying those values
to U1A, U1B, U2A/B, U3B and U5B at +/-16 V is an approximation. U1A and
U2A/B recalculate branch currents at saturation. Other stages apply output
limits after their linear networks. The CR1/CR2 pair uses piecewise linear
interpolation of Vishay 1n4448.pdf Fig. 2 at 25 C, with about 0.68 V at
5 mA. Reverse recovery and junction capacitance are omitted.

The family datasheets 1N5333B-D.PDF and 1N5221B-D.PDF include the 6.2 V
1N5341B and 3.9 V 1N5228B respectively. The heater supply, output protection
and BYV26D bias network are not individually simulated.

## Drive and reverb changes

The two halves of V1 have grid tied to plate and face opposite directions.
R31 feeds the clipping node. The nearby +40 V network powers the heater.
TriodeStage tabulates the node voltage at preparation time with the Thevenin
source from R31, C20 and R39. C20 charge updates at every sample.

The [Rutt grid-current fit, Fig. 10](https://nexp.pt/pdf/AESPaper.pdf#page=12)
provides an approximate onset of conduction. Its use for total current
with tied electrodes and its extrapolation above zero are estimates.
Both references include their 192 ohm source resistance. The CIFTE 12AX7A data sheet
does not provide this combined current curve. Run tools/check_front.py for ngspice checks using the same current law.
Actual tube current still requires bench data.

DrivePreamp.h implements the R22-R25 / C12-C14 input network, U2A feedback
through R26, R27, C15, C16 and the lower leg of R28, then the upper leg,
C17, R29 and U2B with R30 and C18. InputCoupling solves C4 (22 uF) with both
input networks continuously, including the inactive channel load.

R28 is part 002-7943-000 (50k 30C). The supplied midpoint is 15k between
pins 1 and 2. Pin 1 is assumed to face R27. The lower track fraction follows
x^1.737 for normalized travel x, with 35k left on the C17 side at centre.
The schematic does not number the pot terminals. Orientation and the curve
away from centre need confirmation. Mechanical travel and power rating do
not affect the normalized control. The model uses nominal resistance.

Q1 is an enabled analog switch in Drive. The 45 ohm estimate uses Fig. 9
of J113-889353.pdf at 25 C. The 100 ohm entry is a maximum under specified
conditions. Gate switching, CR3/CR42 and leakage are omitted. Q7 (2N4401)
drives the LED. No 2N4403 is listed for this amplifier.

The controls follow approximate marker readings on page 5 of the
owner's manual. Parameter IDs and ranges are unchanged. Existing sessions
can sound different on both channels, including at centre settings.

The common spring return precedes the power amp. SpringReverb.h uses
U6A and U6B filters, an RL approximation of both transducers and three
dispersive round-trip delay paths. The effective decay estimate is 2.16 s.
No recorded tank IR is required. See [calculation and review of Danyuk's
paper](SPRING_AND_TRIODE.md) for assumptions, time constants and tests.

The loop is represented by a fixed gain at the patched -7 dB
setting. External loop jacks, line out and footswitch are omitted.

## Tone and volume networks

The Normal network uses R9-R15 and C5-C7, followed by U1B. The grounded
wiper of R19 changes both the feedback leg and the output load. The Drive
Mid control uses R44 ahead of U5B. Drive Volume changes the feedback
resistance R47 in parallel with C26. The following treble and bass network
includes C27-C30 and R48-R55. U5B retains a fixed TP9 trim of -1.0715 dB.
U4B uses R56/R55, the C31 pole and TL072 swing and slew limits. Centre settings now colour the sound.

RcNetwork uses trapezoidal capacitor histories and eliminates internal nodes
when a control changes. The network assumes linear B pots, a
power curve reaching 15% at centre for 15A pots, and a 1 ohm contact floor.
These approximations and the 182k Normal output load need hardware checks.

The test compares four magnitudes at 15 frequency/control combinations
(80 Hz to 8 kHz) with a separate complex-impedance calculation. Maximum
error across three rates was 0.046 dB. This checks the digital implementation
of the assumed circuit. SPICE and real amplifier measurements remain open.
At unity service sensitivity, 8 mV RMS at 1 kHz and knobs at 5, TP4
measures 7.500 mV. The nominal network gives 8.738 mV. An empirical
7.5/8.738 trim before U1B and a reciprocal adjustment to the existing
mixer trim preserve the overall Normal small-signal gain. Probes run the
Normal branch even in Drive, as required for the note 7 measurement.

TP12 follows TP10 directly. U4A uses C39 in the dry path, R76 and R77
in series after the loaded R75 wiper, and R79/C40 for both returns.
Existing presets can sound about 6 dB drier. Reverb zero retains the
plugin bypass behavior. Both loads use the same U7 feedback model.
TP21 is CP1 to ground. The speaker receives CP1 minus CP2, approximately
4.21 V RMS in the service test. R98 carries the return current.

## Power Sag

Cabinet > Additional > **Power sag** switches the dynamic supply on (default)
or off. Off holds the rails at the calibrated loaded value, as with a very
stiff supply. Switching fades over 12 ms and the supply keeps running in the
background, so turning it back on does not jump.

The amount knob (0 to 10) sets the equivalent transformer resistance per half
winding, 0.5 + 0.1 x amount ohm: 0 is 0.5 ohm, 10 is 1.5 ohm. The default
2.8 is the calibrated 0.78 ohm. Higher values let the rails droop more on loud
hits. Older projects keep their saved resistance on the new knob. Both
controls are automatable and preserved across amp presets.

The reduced 50 Hz supply charges C51 and C52 (2200 uF each) through a
rectifier and assumed 1.8 mH leakage per half winding. It uses the actual
previous sample of speaker current and estimated idle and heater loads.
Rail motion shifts the output clipping knee relative to a 35 V loaded
reference. This does not model mains hum, aging or thermal drift.
The 30-0-30 V secondary is from 050377. Both winding impedance parameters
are estimates. For the ngspice reference use tools/check_power.py run(.78,
1.5,.0018) and evaluate the trace at 60, 170 and 280 ms. The leakage test
adds 5k parallel damping per inductor for convergence. At 1 kHz into 8 ohms,
loaded rails averaged +35.15/-35.50 V in DSP vs +35.18/-35.54 V in SPICE.
Power was 60.14 vs 62.67 W. The transistor and clipping models differ.

## Electrical speaker load

Cabinet > Additional > **Speaker load** changes what the power amp
drives. Off (default) is the calibrated 8 ohm resistor. On is an electrical
model of the KVMetal 12-75 speaker, whose impedance rises at its resonance and in
the treble. The amp then gives more bass thump and more top end, as a real
combo does. It works with the built-in model, loaded impulses and CAB SIM off.
Amp presets preserve the setting. Both paths run continuously and crossfade
in 20 ms.

The amount knob (0 to 100%, default 100%) blends the two complete power amp
outputs, the one into 8 ohm and the one into the speaker. 0% equals the
resistor exactly, 50% is the exact midpoint. Nothing in the circuit model
changes, and both outputs come from the same amp, so they stay in phase.
The effect is strong because U7 has current feedback through R98: its output
voltage follows the speaker impedance. Impulses captured through a real amp
and speaker already contain this effect, so with them start around 0 to 30%.
With row M alone the full 100% is the physically complete case, because the
speaker fit comes from a constant-voltage datasheet curve.

SpeakerLoad.h fits a passive network to the impedance trace in Legend_1258.pdf.
A 7.44 ohm coil resistance and 266.94 uH inductance are in series with two
lossy RL branches and a parallel motional RLC branch. The curve peaks near
99 Hz while the nominal free-air specification is 94 Hz. The phase is
inferred from the network. No cabinet-specific impedance was supplied.
Run `python tools/check_load.py path/to/Legend_1258.pdf` with PyMuPDF to
repeat the magnitude check (200 points, RMS error 0.301 dB, max 1.038 dB).

LoadedPowerStage solves the U7 summing node and speaker current at each
oversampled step. R98 and R99 sense return current. R85 samples TP18 and
R84/R86/C44 feed back CP1. The calculation includes C42 and the voltage
drop across one 0.47 ohm emitter resistor. It assumes ideal bias compensation
and omits driver supply modulation and line-out loading. CR19-22 limit
the estimated current to 4.83 A using 3.9 V, an assumed 0.65 V diode
drop and 2.28 V idle bias. TP18/TP15 sets the driver gain. After limiting, the
actual driver voltage updates the reactive network. The result is differential
voltage across CP1 and CP2. The model omits voice-coil heating and excursion.

| Frequency | Calculated impedance magnitude | Small-signal voltage change vs 8 ohm mode |
|---|---:|---:|
| 99 Hz | 41.86 ohm | +8.61 dB |
| 220 Hz | 8.28 ohm | +0.04 dB |
| 1 kHz | 12.74 ohm | +3.12 dB |
| 4 kHz | 21.12 ohm | +6.61 dB |

These are simulated amplifier changes before cabinet filtering. They are
not measurements of the combo. The digital response was within 0.025 dB
of the continuous-circuit calculation across eight tested frequencies at
4x 44.1, 48 and 96 kHz. Use the resistor setting for the service tests below.

## Cabinet: CAB SIM and the MIC mixer

CAB SIM switches the whole cabinet section. Off sends the bare amp signal,
for external cabinet plugins. The switch fades over 20 ms and leaves the
separate spring output alone.

The MIC mixer has five rows. Row **M** is the built-in model: the speaker
and the box in a single impulse response, computed when the plugin starts.
Both parts are always on together and always in phase. Rows 1 to 4 take
impulse response files.

- **Load** reads WAV, AIFF or FLAC. Only the first channel is used. Leading
  silence below -60 dB of the peak is removed, so every row starts with its
  direct sound and the rows stay time-aligned. Files longer than 1 s are cut
  with a 5 ms fade. Each impulse is scaled to unity at 1 kHz, the same
  reference as the model, so rows start at comparable levels.
- **x** empties the slot. Empty rows are silent.
- Level runs from -60 dB (silent) to 0 dB. **Mute** keeps the slot loaded.
  **Ø** inverts polarity.

Rows add together with no automatic normalisation, so leave headroom when
blending. Mute row M to hear only your impulses. A newly loaded impulse fades
in from silence. The processed impulse is stored inside the project, so the
session opens even if the original file moves. Amp presets leave the mixer
alone. Every row uses JUCE zero-latency partitioned convolution at host
rate. JUCE resamples impulses recorded at another rate.

Projects from earlier versions open with an empty mixer and the model on.
Their microphone, enclosure and source settings are ignored.

### Speaker and box model

Cabinet.h fits the speaker to the red SPL curve on page 1 of
Legend_1258.pdf (a flush wall-baffle measurement at 1 W / 1 m), with unity
near 1 kHz. Across 14 sampled points from 40 Hz to 10.34 kHz the maximum
discrepancy was 1.08 dB. Phase and microphone placement were not measured.

Enclosure.h uses the 520 x 419 x 247 mm shell of the original combo,
estimated 9 mm walls and a central rear opening 45% of total height. It adds
damped axial reflections and inverted rear paths around the edges, for a
centred driver and a listening point 25 cm in front. Gains and damping are
estimates. Panel flex, hardware, grille and covering losses are omitted. The
80 ms box response is filtered by the speaker fit to form row M.

## Automation and performance

The processor reads targets once per host block. The first block starts at the
loaded settings. Later changes ramp over 12 ms, including channel volumes and
the solved tone network coefficients. Retargeting starts at the current
value and preserves capacitor history. Normal and Drive crossfade over
12 ms before the shared spring so the existing tail can ring out.

Run `build\rock700_processor_tests.exe --benchmark` for median elapsed time
per second of mono audio at 48 kHz with 128-sample blocks. This measures
the processor locally and does not predict DAW CPU usage. The automation
test compares 32- and 256-sample blocks with changes aligned to the same
sample positions at 44.1, 48 and 96 kHz. The DSP test compares the power
limiter lookup against the original equation across 240,001 points.

## Reproducing the calibration

From the configured VS developer prompt run

```bat
cmake --build build --target rock700_dsp_tests rock700_processor_tests KVMetalRock700_VST3
ctest --test-dir build --output-on-failure
build\rock700_dsp_tests.exe
```

Drive at 1 kHz, 8 mV RMS, Gain and Reverb 1, remaining knobs 5, cabinet off,
before digital output trim. One input unit represents 1 V and one output
unit represents 80 V. The following readings use the core at 192 kHz.

| RMS volts | TP2 | TP3 | TP5 | TP8 | TP9 | TP10 | TP13 | TP15 | TP18 | TP21 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Schematic | .032 | .300 | 1.05 | 6.5 | 1.7 | .090 | 1.20 | .200 | 4.8 | 4.5 |
| Model | .0316 | .3044 | 1.038 | 6.650 | 1.739 | .0895 | 1.194 | .1908 | 4.578 | 4.331 |

TP14 is 17.89 mV RMS against a 10 mV minimum.
The test allows 5% error at 4x 44.1, 48 and 96 kHz. Several gain ratios
are fitted to these same points. This is a regression check at one level.
At 8 mV RMS and 1 kHz the simulated TP5 RMS levels are 1.040, 1.801 and
12.512 V at Gain 1, 5 and 10. At 10, U2B hits the assumed swing limit for
77.1% of samples. Only Gain 1 has a published target. The small-signal
U2A/B sweep differs from a separate AC calculation by at most 0.115 dB.

PowerStage estimates U7 slew using the MC1436 typical unity-gain rating
of 2 V/us (onsemi-MC1436CDR2-datasheet.pdf, page 2). TP18 includes the
drop across one 0.47 ohm emitter resistor into 8 ohms. The approximation
assumes compensated Darlington junctions. DS_tip142.pdf covers both TIP142
and TIP147. Their switching times at 10 A are outside this calibration.
The separate soft-knee output model uses 24x driver gain, a 33 V rail and exponent
6. In the isolated fixed-rail test at 65 W total into 8 ohms the fundamental is 32.20 V peak and H2-H10
THD is 5.211%. The 16.25 W and 32.5 W checks give 0.081% and 0.622% THD.
On Normal at unity service sensitivity and 100 mV **peak**
the model delivers 9.1 W at Volume 7 and 60.4 W at 10. These are internal
test conditions. The spec lists 100 mV nominal without specifying that sweep.

The JUCE processor test exercises state round trips, preset application,
cabinet preservation, variable blocks and mono processing with and without a separate wet output.
DAW loading and pluginval remain open. Hardware recordings are unavailable. See [PLAN.md](PLAN.md).

### Tone verification and Normal sensitivity

The plugin scales Normal after TP2 by 0.02 for digital instrument levels.
Service voltage tests use 1.0. Normal uses R56/(R20+R21) with estimated
0.76 level calibration. Both channels use the R56/C31 feedback pole.
Normal uses 48x post-power compensation up to Volume 5, tapering above
5 with the R19 feedback gain. The channel blend and spring feed use
matched levels. Existing projects can be much louder on Normal. Start
with low monitoring volume. Run build/rock700_processor_tests.exe --levels
for the synthetic chord comparison at -12 dBFS peak.

In a VS developer shell with ngspice on PATH or under LocalAppData/Programs/ngspice-47 run

    cl /std:c++17 /O2 /EHsc /I src tools/tone_check.cpp /Fobuild/tone_check.obj /Febuild/tone_check.exe
    python tools/check_tones.py

The AC comparison covers 108 small-signal points at 192 kHz internal rate.
It excludes DI sensitivity, Normal calibration, tube clipping and power
saturation. Drive shape is referenced to the centre setting at 1 kHz.

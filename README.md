# RocStyle Hybrid: VST3 model of the Fender Roc Pro 700

A guitar amp model of the Roc Pro 700: Normal channel, Tube Drive channel, reverb,
power section, and a 1x12 cabinet with its own on/off tab. The model comes from the
**service manual schematic** (Fender, May 1996, drawing PR316 rev A), the owner's
manual, and the test points printed on the schematic.

It is **not an exact copy yet**. Some parts are read from the schematic or are spec
values. Others are estimates, marked `[E]` in the code. Listen against the real amp
before trusting the tone.

> Redistribution: the service and owner's manuals are Fender's copyrighted documents.
> They are **not** in this repository. Numbers were transcribed for the model.

## Build

Requirements: Windows, Visual Studio 2022 Build Tools (C++), CMake 3.22+, Ninja.
JUCE 8.0.9 is cloned into `externals/JUCE`.

```bat
:: from a vcvars64 prompt (VS 2022 BuildTools)
cmake -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=cl -DCMAKE_CXX_COMPILER=cl -S . -B build
cmake --build build --target RocStyleHybrid_VST3
```

Output: `build/RocStyleHybrid_artefacts/Release/VST3/RocStyle Hybrid.vst3`.
Copy it to `C:\Program Files\Common Files\VST3\` to make it visible to hosts.

DSP tests (no JUCE, no DAW needed):

```bat
cl /nologo /std:c++17 /EHsc /O2 /I src tests\test_dsp.cpp /Fe:tests\test_dsp.exe
tests\test_dsp.exe
```

## Plugin layout

- **Top bar:** Preset list (Init, Spotless, Shattered Glass, Thick n' Creamy,
  Chunk-i-fied, Austin Blues, Hot Rod).
- **Amp tab:** Normal (Volume, Treble, Mid, Bass), Tube Drive (Gain, Volume, Treble,
  Mid, Bass), Reverb, Output trim (dB), Drive Select.
- **Cabinet tab:** Cabinet on/off.

**Init** = every knob at 12 o'clock (value 5), Normal channel selected, reverb at 5.
This is also the default state of a new instance.

## Spec and schematic values

| Item | Value | Source |
|---|---|---|
| Output | 65 W into 8 ohm at 5% THD | Service manual spec |
| Tube | 12AX7A (V1), Drive channel only | Schematic, owner's manual |
| Tube plate supply | +40 V ("starved plate") | Schematic TP23 |
| Tube cathode | +2.0 V | Schematic TP6 |
| Op-amps | TL072 (U1-U5, U8), MC1436 driver (U7) | Parts list |
| Power devices | TIP142 / TIP147, rails +/-40 V | Schematic |
| Normal path gains | U1A x4 (TP2/TP1), U1B x30 (R16/R17) | Schematic, test points |
| U2B gain | x3.5 (TP5/TP3) | Test points |
| Tone pots | Normal R10 50k, R11 50k, R12 2k; caps C5, C6, C7 | Schematic |
| Clean volume | R19 50k B taper | Schematic |
| Reverb tank | Accutronics 8EB2C1B | Parts list |
| Speaker | Fender Special Design 12", 8 ohm, 75 W (P/N 025923) | Parts list |
| Calibration 1 | 8 mV at 1 kHz in gives 4.5 V at speaker (GAIN 1, others 5) | Schematic TP1, TP21 |
| Calibration 2 | 32.25 V peak (65 W into 8 ohm) at 5% THD | Spec; knee and rail chosen to match |
| Nominal input | 100 mV | Service manual spec. Used to set the Normal level (see `kNormalTrim`). |
| Cabinet | Open back: no rear panel in the cabinet parts list; the speaker is visible from behind | Service manual parts list, owner's memory of the amp |

Calibration 2 is measured in the tests: 5.23% THD at the 65 W point.

## Cabinet model

- Open-back 1x12: no box, so the rear wave cancels the front at low frequencies.
  Modelled as a 2nd-order high-pass at 80 Hz, Q 0.707 (no box resonance).
- Plus a cone-breakup peak (3.2 kHz, +5 dB) and a mic roll-off (6.5 kHz).
- The bass roll-off is an estimate. The Fender speaker's Thiele-Small values are not
  published, and the open-back response was not measured.
- It is a filter model, not a measured IR.

## Power amp and clean level

- The power section is a soft knee, `y = rail * u / (1 + |u|^6)^(1/6)`, not `tanh`.
  A tanh limiter was already about 1% THD at half power, which made the clean channel
  distorted early. With the knee: 0.07% at 16 V (half power), 5.2% at 32.25 V.
- The Normal channel is trimmed so 100 mV (nominal) at Volume 10 gives about 65 W.
  At Volume 7 the same 100 mV gives about 19 W at 0.13% THD.

## Presets (page 5 of the owner's manual)

The knob positions were read from the manual's illustrations. They are **approximate**,
probably within one or two steps. Check them against the page. The values are in
`src/dsp/Presets.h`.

## Estimates (`[E]`, tune these)

| Constant | Value | Why it is an estimate |
|---|---|---|
| `kGridBias` | -0.3 V | Schematic gives cathode +2 V, but grid DC comes from the U2B network, not traced. At -2 V the tube is cut off on a +40 V plate. |
| `kPlateLoad` | 100 kOhm | R31 is the only 100k in the plate path. Its role is not confirmed. |
| `kPostGain` | 0.062 | Fitted so calibration 1 gives 4.5 V. Fitted to one point, not validated. |
| `kU2aMinDb / kU2aRangeDb` | 24 / 24 dB | GAIN pot R28 network reduced to a range. |
| `kPowerGain` | 26 | Closed-loop gain of the power amp. Not derived from the feedback network. |
| `kPowerRail`, knee exponent 6 | 33 V, p = 6 | Chosen so 65 W gives 5% THD and half power stays clean. Not derived from the output stage. |
| `kNormalTrim` | 0.115 | Sets the Normal level so 100 mV (nominal) at Volume 10 gives about 65 W. The schematic test points are not tied to a known input level, so this is a calibration choice. |
| Tone stacks | Active shelves and a bell | Passive RC network not fully traced. |
| Cabinet | See above | Roll-off frequency and Q are estimates. |
| Spring reverb | Allpass chain plus two combs | Models the spring character, not the 8EB2C1B tank. |
| Volume taper | (knob/10)^2 | Approximates a B taper. |

## Not modeled (yet)

- Full nodal analysis of the tone stacks and the Drive path.
- The input network and the >1 MOhm input impedance. Only the 100 mV nominal level is
  used, through `kNormalTrim`.
- SEND/RETURN loop, the LEVEL switch (-16/-7/+4 dB), line out, footswitch.
- The 1000 model: it has two drive pre-amps (GAIN 1 / GAIN 2) and MID SHIFT. The 700
  has one GAIN knob.

## Checks that exist

`tests/test_dsp.cpp` runs:
- Anchor: 4.54 V at speaker vs 4.5 V (calibration 1).
- 65 W point: 32.25 V peak, THD 4.96% (spec 5%).
- Cabinet: bass below 60 Hz cut by more than 6 dB; 1 kHz within about 2 dB.
- Init equals the defaults; every preset runs with finite output.
- Finite output and bounded peaks at extremes, gain ordering, bass boost, reverb tail.

These checks do not verify tone. VST3 build and export entry points are checked
(`GetPluginFactory`, `InitDll`, `ExitDll`).

Not yet done: a DAW load, a validator (pluginval), and any listening test.

## Next steps

1. Listen against your memory of the 700 and report what is off.
2. Verify the preset knob positions against page 5 and correct them in `Presets.h`.
3. Trace the Drive path and tone stack netlist to replace the approximations.
4. Confirm the plate load and grid DC, or measure them.
5. Replace the cabinet with a measured IR if you can record one.

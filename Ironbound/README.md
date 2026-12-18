# Ironbound v0.2.1: high-gain thrash amp VST3 with dual IR loader

Voiced for a tight, aggressive, mid-forward modern thrash / metal tone (the Sylosis kind of sound).

## Signal chain
Input → Gate detector → Boost (Tight / Drive / Tone / Level) → **Rhythm or Lead preamp** (oversampled)
→ **Gate** → Bass / Mid / Treble → Depth / Presence + power amp → **Dual IR loader** (or built-in cab) → Lo/Hi cut → Output

## Features
- **Gate** with threshold, release, 6 dB hysteresis, 10 ms hold and a "gate open" light. It listens to the clean guitar *before*
  the boost but cuts *after* the preamp, so the amp's own hiss is gated too.
- **Boost** (Tight / Drive / Tone / Level): tightens the low end and pushes the preamp, like a tube-screamer-style pedal in front of the amp.
- **Rhythm and Lead channels**: Lead has more gain, fatter low mids, a mid hump around 900 Hz and an extra smooth stage for sustain, plus its own
  Gain and Volume. Switching crossfades over 30 ms (no clicks). "Lead Channel" is automatable.
- **Tone stack and power amp**: Bass / Mid / Treble, Depth (low resonance) and Presence (high shelf).
- **Dual IR loader**: slots A and B, each with Level and Lo Cut, a Blend A/B knob and an Invert B switch (flip it if blending two mics thins out the
  low end). One IR loaded → only that one is used. None loaded → built-in cab. IR paths are saved with the project.
- **Lo Cut / Hi Cut / Output** at the end of the chain.
- **5 factory presets** (menu at top right): Thrash Rhythm, Modern Chug, Singing Lead, Old-School Crunch, Djent Tight. They set the gate, boost, amp
  and EQ but leave your IRs and input/output levels alone.
- Mono or stereo in, mono or stereo out (stereo inputs are summed to mono, the amp is mono like a real one).

## Gate tips
Set Gate Thr so the light goes dark the moment you mute the strings. Use a short Release (20-60 ms) for fast stop-start riffs
and a longer one (120-200 ms) for leads, so note tails don't get chopped.

## What changed in v0.2.1 (audit + performance pass)
**Fixes** (the first three were reproduced against the old code with a test harness)
- A single NaN/Inf (bad host data or a bad IR) used to poison the IIR filters and the gate forever: every later sample stayed NaN until the plugin was
  reloaded. The block is now muted and the plugin resets itself.
- Loading a file that isn't readable audio used to mark the IR slot as loaded anyway, bypassing the built-in cab with no IR behind it. Files are now
  validated first, and a bad file leaves the slot untouched.
- Opening a project whose IR file moved or was deleted used to keep the *previous* IR loaded in that slot. The slot is now cleared.
- Added `reset()`: transport start/stop no longer plays stale filter, gate, oversampler or convolution tails.
- Hardening: the file-dialog callback can no longer touch the editor after it was closed; IR file paths are accessed under a lock (the host may
  save state from another thread); IR names in the window refresh when the host loads a project, not only after a click.
- Tail length now covers the longest allowed IR (1 s) so hosts don't cut the end of a render.
- Windows build: the C++ runtime is linked statically (no "VCRUNTIME140.dll missing" on other PCs), and auto-copy into
  `C:\Program Files\Common Files\VST3` is now OFF by default (it fails the build without Administrator rights).
- CMake now defaults to an optimised Release build when no build type is given.

**Performance**
- `tanh` in every distortion stage is now a fast rational approximation: the preamp runs about 4.7x faster on x86/glibc, and the difference vs
  `std::tanh` is below -58 dB (see `Tests/DspSelfTest.cpp`).
- Oversampling adapts to the host sample rate (44.1/48 kHz: 4x, 88.2/96 kHz: 2x, 176.4 kHz and up: off), so high-rate sessions don't pay twice.
- Filter coefficients (sin/cos/pow) are recomputed only when a knob moves, not on every audio block.
- Parameters are read through cached pointers (no string lookups on the audio thread); the gate multiply, input/output smoothers and the lead/rhythm
  paths skip work when nothing is changing; impulse responses are capped at 1 s (guitar cabs are 20-500 ms).
- Editor is opaque (cheaper compositing).

## Build
Easiest: push to GitHub and download the VST3 from the **Actions** tab (Windows, macOS and Linux are built automatically, and the DSP self-test runs).

Locally (needs CMake 3.22+, a C++17 compiler and internet for the first configure, which downloads JUCE):
```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
```
Output: `build/Ironbound_artefacts/Release/VST3/Ironbound.vst3`

Optional: `-DIRONBOUND_COPY_AFTER_BUILD=ON` installs it after building (Windows: run the terminal as Administrator),
`-DIRONBOUND_BUILD_TESTS=ON` builds the JUCE-free DSP self-test (`ctest --test-dir build -C Release`).

Install folders: Windows `C:\Program Files\Common Files\VST3\`; macOS `~/Library/Audio/Plug-Ins/VST3/`
(then `xattr -cr ~/Library/Audio/Plug-Ins/VST3/Ironbound.vst3`, since the build is unsigned); Linux `~/.vst3/`.

Note: Ironbound is an independent plugin. It isn't affiliated with or endorsed by Sylosis.

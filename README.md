# Headclipper

Headclipper is an independent JUCE-based VST3 clipper project. It uses a soft, friendly visual theme and bundles the Montserrat variable font under the SIL Open Font License.

## Current V1 scope

- VST3 and Standalone targets, with mono/stereo layouts.
- Hard, soft, sine, and tube clipping curves.
- Input, ceiling, knee, output, auto gain, and Delta listen controls.
- Selectable 1x, 2x, 4x, 8x, and 16x oversampling, with reported latency.
- A 60 Hz input/output waveform view backed by 32-sample min/max buckets, an adjustable 1x-to-8x view zoom, and an atomic audio-to-UI display buffer.
- A segmented green/yellow/orange/red aggression meter driven by clip depth and clip density, plus numeric depth, density, and an approximate residual-distortion estimate.
- Sensitivity control that changes the meter's visual response while leaving the reported measurements unscaled.

The first build focuses on a real-time safe processing structure: display frames use preallocated storage and atomics; the audio callback does not allocate for metering or wait on a UI lock.

## Build on Windows

Requirements: CMake 3.22 or newer, Visual Studio 2022 with the C++ desktop workload, and a network connection for the first JUCE fetch.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release --target Headclipper_VST3
```

The project pins JUCE 8.0.6 via CMake FetchContent. The VST3 bundle is generated under `build/Headclipper_artefacts/Release/VST3/`.

## Notes before release

- JUCE is dual licensed under AGPLv3 and its commercial licence. Choose a compliant licence before distributing the plugin; the [official licensing FAQ](https://juce.com/get-juce/) explains the current terms.
- The oversampling choice changes reported host latency; verify automation and host behavior in the target DAWs before distribution.
- Auto gain is a slow RMS level match for A/B auditioning. It can raise peaks above the clip ceiling because it runs after the clipping stage.
- Distortion is currently an approximate residual-to-input ratio, not a spectral/THD measurement.
- The Montserrat font is bundled with its SIL Open Font License text.
- Multiband, M/S, asymmetry, auto-ceiling, and spectral overlay remain later-scope items.

## Market notes

The V1 feature selection draws on public feature and manual descriptions of established products:

- [StandardCLIP](https://siraudiotools.com/manual.php?id=standardclip) offers several clipping behaviors and detailed oversampling controls; its manual also presents transfer-function and waveform views.
- [KClip 3](https://kazrog.com/products/kclip-3/) combines multiple clipping characters, oversampling, color-coded clipping visualization, and Delta monitoring.
- [Newfangled Saturate](https://www.newfangledaudio.com/saturate) highlights detail preservation and Delta listening, with a separate anti-aliasing mode.
- [Softube Clipper](https://www.softube.com/plug-ins/clipper)'s dual-stage RMS/peak approach is a useful reference for a future character or transient-focused stage.

Headclipper implements its own DSP and interface; these products are references for workflow and feature selection.

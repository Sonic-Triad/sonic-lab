# Sonic Lab

Triad's collection of audio plugins. Each plugin builds as its own Audio Unit
(`.component`) for GarageBand and Logic on macOS. They share one copy of JUCE
and a common set of Triad branding, styling and analysis code.

| Plugin | Folder | AU codes | What it does |
| --- | --- | --- | --- |
| Triad Overdrive | [`plugins/TriadOverdrive`](plugins/TriadOverdrive) | `aufx Ovd1 Trdt` | Guitar overdrive: Drive, Tone and Level, 4x-oversampled soft clipping, live input/output spectrum |
| Triad EQ | [`plugins/TriadEQ`](plugins/TriadEQ) | `aufx Eq01 Trdt` | Guitar EQ: low cut (40–200 Hz), body, sweepable mid and air, response curve over the live input/output spectrum |
| Triad Delay | [`plugins/TriadDelay`](plugins/TriadDelay) | `aufx Dly1 Trdt` | Guitar delay: eighth, dotted eighth, or quarter; Host or Tap tempo (tapped BPM is saved in the preset; Sync is not automatable); feedback, mix, tone, modulation, and a stacked eighth/dotted-eighth |
| Triad Comp | [`plugins/TriadComp`](plugins/TriadComp) | `aufx Cmp1 Trdt` | Guitar compressor: Strum and Sustain, Squeeze macro, parallel blend, program-dependent release, gain-reduction meter |
| Triad Rig | [`plugins/TriadRig`](plugins/TriadRig) | `aufx Rig1 Trdt` | One window for the chain, with per-module bypass. Orders: Overdrive > EQ > Comp > Delay (default), Comp > Overdrive > EQ > Delay, and Overdrive > Comp > EQ > Delay. Delay stays last |

![Triad Overdrive, dark](plugins/TriadOverdrive/screenshot.png)
![Triad Overdrive, light](plugins/TriadOverdrive/screenshot-light.png)

## Layout

```
CMakeLists.txt            builds JUCE, triad_shared, triad_dsp, and every plugin
cmake/TriadPlugin.cmake   triad_add_plugin(): Triad defaults for each plugin
.github/workflows/ci.yml  macOS build, auval, snapshots, and DSP tests
external/JUCE/            JUCE, a git submodule pinned to a release tag
shared/triad_dsp/         DSP cores shared by the plugins and Triad Rig
shared/triad_shared/      JUCE module shared by all plugins
  ui/                       TriadLookAndFeel, TriadHeader, TriadTheme, SpectrumAnalyzer, GainReductionMeter
  dsp/                      SpectrumTap, GainReductionTap
shared/assets/            triad_logo.png and triad_logo_light.png, embedded as TriadAssets
plugins/<Name>/           CMakeLists.txt, Source/, tests/, and optional snapshot.args
tools/EditorSnapshot/     renders a plugin's window to a PNG (optional)
scripts/                  build_and_install.sh and ci_snapshot.sh
```

## Requirements

- macOS 11 or later, with the Xcode Command Line Tools (`xcode-select --install`)
- CMake and Ninja: `brew install cmake ninja`

## Getting started

Clone with the JUCE submodule:

```bash
git clone --recurse-submodules https://github.com/Sonic-Triad/sonic-lab.git
```

Build every plugin, install it to `~/Library/Audio/Plug-Ins/Components` and run Apple's `auval` validator on it:

```bash
scripts/build_and_install.sh
```

Or just one:

```bash
scripts/build_and_install.sh TriadOverdrive
```

Restart GarageBand afterwards so it picks up the new version.

The header's DARK/LIGHT switch is shared by every plugin. The choice is stored in `~/Library/Application Support/Triad` under the key `theme`. It is not written into plugin state, so presets do not carry it.

## Adding a plugin

1. Create `plugins/<Name>/` with a `Source/` folder (copying `TriadOverdrive` is the quickest start).
2. Add `plugins/<Name>/CMakeLists.txt`:

   ```cmake
   triad_add_plugin(<Name>
       PRODUCT_NAME "Triad <Something>"
       VERSION 1.0.0
       PLUGIN_CODE Abc1          # 4 characters, unique in this repo, at least one uppercase
       BUNDLE_SUFFIX something   # bundle ID becomes tech.triad.something
       SOURCES
           Source/PluginProcessor.cpp
           Source/PluginEditor.cpp)
   ```

3. Include `<triad_shared/triad_shared.h>` for `TriadLookAndFeel`, `TriadHeader`, `TriadTheme`, `SpectrumAnalyzer`, `GainReductionMeter`, and `SpectrumTap`. Include `<triad_dsp/triad_dsp.h>` for the DSP cores. `triad_add_plugin` links both modules.
4. Add the plugin to the table above, then run `scripts/build_and_install.sh <Name>`.

The root CMakeLists picks up any folder in `plugins/` that has a `CMakeLists.txt`.
Every plugin uses the manufacturer code `Trdt`, so GarageBand groups them under
"Triad". Never reuse a `PLUGIN_CODE`, and never change one after release:
GarageBand projects use it to find the plugin.

## Window snapshots

To check a plugin's window without opening GarageBand, build its snapshot tool.
It plays a test guitar note through the plugin and saves the window as a PNG:

```bash
cmake -S . -B build-snapshot -G Ninja -DCMAKE_BUILD_TYPE=Release -DSONIC_LAB_BUILD_SNAPSHOT_TOOL=ON
cmake --build build-snapshot --target TriadOverdriveSnapshot
build-snapshot/plugins/TriadOverdrive/TriadOverdriveSnapshot_artefacts/Release/TriadOverdriveSnapshot out.png drive=0.9 tone=0.8
cmake --build build-snapshot --target TriadEQSnapshot
build-snapshot/plugins/TriadEQ/TriadEQSnapshot_artefacts/Release/TriadEQSnapshot out.png midGain=0.15 midFreq=0.7
cmake --build build-snapshot --target TriadDelaySnapshot
build-snapshot/plugins/TriadDelay/TriadDelaySnapshot_artefacts/Release/TriadDelaySnapshot out.png mix=0.45 feedback=0.4 tone=0.55 mod=0.3 stack=1
cmake --build build-snapshot --target TriadCompSnapshot
build-snapshot/plugins/TriadComp/TriadCompSnapshot_artefacts/Release/TriadCompSnapshot out.png squeeze=0.85 blend=0.65 mode=1
cmake --build build-snapshot --target TriadRigSnapshot
build-snapshot/plugins/TriadRig/TriadRigSnapshot_artefacts/Release/TriadRigSnapshot out.png od_drive=0.7 eq_midGain=0.75 comp_squeeze=0.8 comp_mode=1 dly_mix=0.5 dly_stack=1
```

Parameter values are normalised from 0 to 1. `midGain=0.15` is about −8 dB and `midFreq=0.7` is about 1.7 kHz. For Triad Comp, `mode=0` is Strum and `mode=1` is Sustain. `theme=light` or `theme=dark` selects the palette without writing the shared preference.

`plugins/<Name>/snapshot.args`, when present, is the same normalised `id=value` list. `scripts/ci_snapshot.sh` passes its first line to that plugin's snapshot tool. CI saves both `<Plugin>.png` (dark) and `<Plugin>-light.png`.

## CI and tests

[`.github/workflows/ci.yml`](.github/workflows/ci.yml) runs on macOS for every pull request and every push to `main`. It builds all five Audio Units with LTO off (`SONIC_LAB_ENABLE_LTO=OFF`), ad-hoc signs them, and runs `auval` on each. It renders both snapshot themes and runs `TriadCompGainTest`, `TriadDelayTimingTest`, and `TriadRigChainTest`. Those tests are built when CMake is configured with `-DSONIC_LAB_BUILD_DSP_TESTS=ON`.

## Distribution

The build script signs plugins ad hoc, which is enough to run them on this Mac.
To share a plugin with other people, sign it with a Developer ID certificate
and notarize it with Apple.

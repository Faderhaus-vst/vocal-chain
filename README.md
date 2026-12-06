# Vocal Chain

VST host for your vocal chain: presets, faders with level meters, monitoring and VB-CABLE output.

Microphone → chain of VST3/VST2 plugins → an output that Discord, OBS and other programs can use as a microphone.

Part of [Faderhaus](https://github.com/Faderhaus-vst), the free open-source plugin suite for Windows. The easiest way to install it is the Faderhaus app.

Deutsch: [docs/README.de.md](docs/README.de.md)

## Setup for Discord / OBS (VB-CABLE)

1. Install **VB-CABLE** (free): <https://vb-audio.com/Cable/>, then restart Windows.
2. Vocal Chain → Settings → Audio → **For other programs**: pick `CABLE Input (VB-Audio Virtual Cable)`
   (done automatically on first start). Keep “Exclusive – not in desktop audio” switched on.
3. In Discord/OBS choose **“CABLE Output”** as the microphone.
4. **Monitor via**: the Windows default device (default for new installs, follows changes in Windows) or any playback device.
   You only hear yourself while “Monitor” is on.

| Output | gets your voice |
|---|---|
| For other programs (VB-CABLE) | always |
| Monitor via (headphones/speakers, Windows default device) | only with “Monitor on” |
| Driver output (ASIO only, if chosen under “Monitor via”) | only with “Monitor on” |

**Why exclusive?** Programs that record the audio of all apps while streaming (Discord screen share with sound,
OBS application audio, Xbox Game Bar) capture everything a program plays in shared mode – including a virtual cable.
Your voice would then arrive twice: once as the microphone and once as app audio. Played exclusively, no other program
can capture it. If exclusive mode is not possible, Vocal Chain falls back to shared mode and warns in the status bar
and in the settings. Monitoring is never sent to the device that serves as the output for other programs.

## Latency

Vocal Chain adds no latency of its own: plugins run directly in the audio callback. Latency comes only from the
audio driver (buffer size) and from plugins with lookahead; both are shown in the status bar.

- **Best choice: ASIO** with a buffer of 64–128 samples (≈ 3–6 ms).
- Without ASIO, “Windows Audio (Exclusive Mode)” is usually faster than “Low Latency Mode”.
- The path to VB-CABLE and to the monitoring device has a small buffer (one block) so two devices with
  different clocks can run together. Monitoring via the ASIO driver output has no such buffer.

## Plugins

- **VST3** (`.vst3`) and **VST2** (`.dll`, 64-bit only).
- Settings → Plugins → **Plugin folders**: any number of folders; “Scan folders” reads them all,
  “Take over from Faderhaus” uses the plugins the Faderhaus app found.
- Plugins that crash while scanning go on a block list. If a plugin crashes while the chain loads, the chain is not
  loaded automatically on the next start (backup: `LastChain.backup.xml`).

Settings, presets (`*.vchain`) and the plugin list live in `%APPDATA%\VocalChainHost`.

## Updates

On start (and every 6 hours) the app checks this repository for a newer release – no token, no account.
The new `VocalChain.exe` replaces the running one and the app restarts; presets and settings are kept.
Release notes are shown in the app language (English part first, then a line starting with `**Deutsch:**`).
Keep the app in a folder you can write to (e.g. `%LOCALAPPDATA%\Programs\Vocal Chain`), not under `C:\Program Files`.

## Language

English and German. By default it follows Windows (German Windows → German, otherwise English); Settings →
Appearance → **Language** can fix it to English or German. The choice is stored in `%APPDATA%\Faderhaus\settings.json`
(key `appLanguage`) and shared with Audio Splitter.

## Build

Requirements: Windows 10/11, Visual Studio 2022 (Desktop development with C++), CMake 3.22 or newer, Git.

```
git clone --recursive https://github.com/Faderhaus-vst/vocal-chain.git
cd vocal-chain
cmake -S . -B build -A x64
cmake --build build --config Release
```

The `--recursive` matters: JUCE and the other libraries come in as git submodules. The built files land under `build\..._artefacts\Release\`.

Tests: `DesignSystemTest`, `VocalChainI18nTest` (no missing translation) and `VocalChainRoutingTest` (where the
signal goes) are built alongside the app.

## License

Vocal Chain is licensed under the [GNU Affero General Public License v3.0](LICENSE).

Third-party code:

- [JUCE](https://github.com/juce-framework/JUCE) (AGPLv3 / commercial dual licence) as a git submodule in `libs/JUCE`. JUCE bundles the Steinberg VST3 SDK (MIT).
- [FST](https://git.iem.at/zmoelnig/FST) (GPLv3, compatible with AGPLv3) as a git submodule in `libs/FST`, for loading VST2 plugins.
- `design/` is a copy of the [Design System](https://github.com/Faderhaus-vst/design-system) (AGPLv3); it is changed there, not here.

“VST” is a trademark of Steinberg Media Technologies GmbH.

## Contributing

Issues welcome; this repo is maintained by the owner, pull requests may not be merged.

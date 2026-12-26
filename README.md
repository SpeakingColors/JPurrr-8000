# JPurrr-8000

<p align="center"><a href="https://ko-fi.com/studio87"><img src="https://raw.githubusercontent.com/SpeakingColors/.github/main/assets/kofi-banner.svg" alt="Support Studio 87 on Ko-fi" width="440"></a></p>

Nice twist on a trance classic, a nod to the famous JP-8000.

A free and open source VST3 synth and standalone app for Linux, Windows and macOS, in the spirit of the late 90s JP-8000 and JP-8080.

![The JPurrr-8000 Sound page](docs/screenshot.png)

## Status

Version 0.3.6. New in 0.3.6: the window is drawn right again (in 0.3.4 and 0.3.5 everything sat in the left part of the window and overlapped) and the synth has the newer Studio 87 cat head. Since 0.3.5: on Linux one file to double click installs the plugin, the app and the manual, also for DAWs from Flathub. The synth engine, the FX chain, the MASTER section, factory sounds (112), the MIDI map and JP-8000/JP-8080 SysEx patch import and export are in. New in 0.3.2 to 0.3.4: SUPER SAW TYPE on OSC 1 (SW 1 ours, SW 2 JE-8086 voicing, tighter and punchier, SW 3 thick Jup-8000 V voicing, fatter and heavier, with different detune spread, low weight and saturation, not only brightness). New in 0.3.4: filter TYPE is a drop down menu with 10 types (HPF, BPF, LPF, NOTCH, PEAK, MOOG LADDER, ACID, SCREAMER, FORMANT, COMB), SAW HP SOFT or STEEP, gentler resonance at the top and on high notes, and 18 more lead hooks in the built-in player. New in 0.3.1: the gear button in the top bar now has Sound engine options (oscillator style Classic or Clean, anti-aliasing Standard or High, oversampling Auto, 1x, 2x or 4x); the defaults keep every sound as it was. Earlier: 0.2.0 brought your own FX block presets, a playable keyboard strip with BEND and MOD wheels, and DUAL and SPLIT with a different sound in each part (EDIT PARTS). The window is built from the approved design mockup ([docs/mockups/JPurrr-8000-mockup-v3.9.html](docs/mockups/JPurrr-8000-mockup-v3.9.html)). Not done yet: voice modulator, external input, RPS recording, Motion. See [ROADMAP.md](ROADMAP.md) for the full list.

## The idea

- **Sound page:** the JP-8000 front panel experience: Super Saw (three types: SW 1 ours, SW 2 JE-8086 voicing, SW 3 thick Jup-8000 V voicing) and the other oscillators, filter, LFOs, amp, arpeggiator, effects, key modes, patch select display.
- **FX page:** our own twist. A mix ready chain (trance gate, drive stack, low end, M/S EQ, transient, tamer, glue, widener, auto pan) and a MASTER page (opto leveller, OTT style squeeze, a four band multiband compressor and limiter, clipper and limiter), so every sound comes out sounding finished. Every block has its own preset menu.
- Live displays that react to the sound going through.
- **Block presets:** every FX block has a preset menu with factory settings. SAVE keeps the knobs of a block as your own preset (it then shows under YOUR PRESETS); the ... button renames or deletes it.
- **Keyboard strip:** a piano at the bottom of the window with BEND and MOD wheels. Play it with the mouse or the computer keys, laid out like Ableton Live (`A S D F G H J K L ; '` are the white keys, `W E T Y U O P` the black keys, `Z` and `X` move the octave, `C` and `V` set the velocity). BEND springs back, MOD stays where you leave it. The PREVIEW switch hides it. The BEND UP and BEND DOWN knobs sit next to the BEND wheel. The strip plays the sound itself and sends no MIDI out.
- **Player:** the PLAYER switch (VOLUME box, next to PREVIEW) shows a bar above the piano with a looping MIDI player: 162 original pieces (uplifting trance melodies, backings and riffs), BPM, LOCK, TRANSPOSE, LOAD MIDI FILE for your own files and EXPORT MIDI to save a piece as a .mid (or drag it into your DAW). It plays through the current sound, so you can test a sound without playing.
- **Sound engine options:** the gear button opens Settings with three choices for a cleaner or more classic oscillator: style (CLASSIC raw Super Saw like the original, or CLEAN band limited), anti-aliasing (STANDARD 2 point or HIGH 4 point) and oversampling (AUTO, 1x, 2x or 4x). Measured numbers are in the manual. The defaults keep every sound exactly as it was.
- **EDIT PARTS:** in DUAL and SPLIT the UPPER and LOWER parts each keep their own sound. EDIT PARTS opens a band with the two sounds and a keys map; in SPLIT the split point is a marker on the keyboard strip that you drag. The window height follows the page: the SOUND, CHAIN and MASTER pages have different heights, the strip and the PARTS band add to them.
- Presets: load and save our own `.json` format, and import JP-8080 SysEx patches and banks (`.syx`); an Export dialog that asks for the format (JSON text, JP-8080 or JP-8000 SysEx), one sound or the whole bank, the device ID (17 to 32) and the destination (edit buffer or a user slot A11 to B88). MIDI CC and NRPN control is documented in [docs/midi-and-sysex.md](docs/midi-and-sysex.md).

Works 100% offline.

## Install

Download from the [latest release](https://github.com/SpeakingColors/JPurrr-8000/releases/latest) either `JPurrr-8000-v<version>.zip` (one zip with the installers for Windows, macOS and Linux, the manual and an `INSTALL.txt`) or just the file for your system. Close your DAW first and rescan plugins afterwards. Presets and settings are never removed by an uninstall. Every release has a `SHA256SUMS.txt` to check your download.

**Linux (x86_64):** unpack `JPurrr-8000-<version>-Linux-x86_64.tar.gz` and run `./install.sh`. It installs for your user only, no root needed: the plugin to `~/.vst3`, the standalone app to `~/.local/bin`, plus a menu entry. `./install.sh --dry-run` shows what it would do, `./install.sh --uninstall` removes it again, `sudo ./install.sh --system` installs for all users (not on immutable systems such as Bazzite).

**Windows 10 and 11 (64 bit):** run `JPurrr-8000-<version>-Windows-x64-Setup.exe`. The plugin goes to `C:\Program Files\Common Files\VST3`, the standalone app to `C:\Program Files\Studio 87\JPurrr-8000`. The setup is not signed, so SmartScreen may show "Windows protected your PC": click More info, then Run anyway. Uninstall in Settings, Apps.

**macOS (Apple silicon and Intel):** open `JPurrr-8000-<version>-macOS.pkg`. It is not signed or notarized by Apple (their program costs 99 US dollars a year; this project is free), so macOS warns the first time. Easiest: download it in Terminal, which adds no warning mark: `curl -L -o ~/Downloads/JPurrr-8000.pkg <release download URL of the .pkg>` then `open ~/Downloads/JPurrr-8000.pkg` (tested on a Mac: no warning). Other ways, and why, are in [docs/macos-install.md](docs/macos-install.md). The plugin goes to `/Library/Audio/Plug-Ins/VST3`, the app to `/Applications`. The uninstaller is `uninstall.command` in `/Library/Application Support/Studio 87/JPurrr-8000`. Prefer drag and drop? Releases that list `JPurrr-8000-<version>-macOS.dmg` have the plugin alone: open it and drag `JPurrr-8000.vst3` onto the VST3 folder shortcut (same warning rules, see [docs/macos-install.md](docs/macos-install.md)).

**Just copy the plugin:** the VST3 is a folder. Copy `JPurrr-8000.vst3` to `~/.vst3/` (Linux), `C:\Program Files\Common Files\VST3\` (Windows) or `/Library/Audio/Plug-Ins/VST3/` (macOS; run `xattr -dr com.apple.quarantine JPurrr-8000.vst3` on it first).

## Manual

The user manual is [docs/manual/JPurrr-8000-manual.pdf](https://github.com/SpeakingColors/JPurrr-8000/blob/main/docs/manual/JPurrr-8000-manual.pdf) (source: [docs/manual/manual.md](docs/manual/manual.md)). Rebuild it with `python3 scripts/build_manual.py` (needs the Python packages `markdown`, `playwright` and `pypdf`, and `playwright install chromium`). The screenshots in `docs/manual/img/` are taken from the real plugin editor with the `jpurrr_snapshot` tool.

## App icon

The icon (orange cat on indigo) lives in [assets/icon](assets/icon). `python3 tools/make_icons.py` makes every file the installers use (Windows .ico, macOS .icns, Linux PNG sizes and SVG). The steps for other apps are in [docs/app-icons-checklist.md](docs/app-icons-checklist.md).

## Build from source

Needs CMake 3.22 or newer and a C++17 compiler. The plugin build fetches JUCE by itself (pinned in `plugin/CMakeLists.txt`).

```sh
# core tests with sanitizers (Linux, macOS)
sh tests/run.sh

# plugin: VST3 and standalone
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DJPURRR_BUILD_PLUGIN=ON -DJPURRR_BUILD_TESTS=OFF
cmake --build build --parallel 2
# result: build/plugin/JPurrr8000_artefacts/Release/{VST3,Standalone}
```

On Linux install these packages first (Debian and Ubuntu names): `libasound2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev libxext-dev`. On Windows use `-A x64` and `--config Release`. For a universal macOS build add `-DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"`.

Releases are built by GitHub Actions: pushing a tag like `v0.2.0` (it must match the version in `CMakeLists.txt`) builds all three systems, makes the installers and publishes the release. `scripts/` and `installer/` hold the packaging.

## Licence

AGPL-3.0-or-later. See [LICENSE](LICENSE).

Not affiliated with or endorsed by Roland or Arturia. All names belong to their owners.

## Support

Free to use. If you like it, you can leave a tip on [Ko-fi](https://ko-fi.com/studio87).

## Code signing policy

See [docs/code-signing-policy.md](docs/code-signing-policy.md). Windows signing is free code signing provided by SignPath.io, certificate by SignPath Foundation, once approved. Until then the Windows installer is unsigned.

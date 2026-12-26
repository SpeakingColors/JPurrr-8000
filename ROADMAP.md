# Roadmap

Rough order. Nothing here is promised for a date.

## Done in 0.1.0
- Native JUCE window built from the approved mockup (all pages, dialogs, tooltips, live displays).
- Sound engine: Super Saw and the other oscillators, filter, envelopes, LFOs, arpeggiator, key modes, 51 factory sounds.
- FX: tone, delay, 13 multi-FX types, the MIX READY chain and the MASTER page.
- Presets: own JSON format, JP-8080 and JP-8000 SysEx import and export.
- MIDI: CC map (JP-8080 factory numbers), RPN, own NRPN scheme (see docs/midi-and-sysex.md).
- Installers for Linux, Windows and macOS, PDF manual.

## Done in 0.2.0
- Dual and Split with a different sound per part: UPPER and LOWER cards (EDIT PARTS on the SOUND page), PANEL SELECT edits one part or both, both sounds are saved with the session.
- Keyboard strip with BEND and MOD wheels (mouse and computer keys), PREVIEW switch, split marker and part tints on the keys.
- Your own FX block presets: SAVE, rename and delete on every block, listed under YOUR PRESETS.
- A window height for each page (with or without the keyboard strip and the PARTS band).
- Arpeggiator: checked end to end through the plugin (button, strip and MIDI notes, host tempo, MODE, RANGE, HOLD). Fixed: a step could fire three times in a row and skip notes of the pattern; a new chord starts at the beginning of the pattern; the TEMPO knob sets the speed when the host gives no tempo (Standalone).

## Done in 0.2.1
- An Export dialog that asks about the format (JSON text, JP-8080 or JP-8000 SysEx), one sound or the whole bank, the device ID (17 to 32) and the destination (edit buffer or a user slot A11 to B88), and lists the warnings. It replaces the old rule of putting 8000 in the file name.
- Engine fixes from the check against the JP-8000 manual (docs/engine-check-jp8000.md): delay sync past the limits, key follow at -64, mod lever LFO is a triangle, Auto Pan ignores LFO 1 Fade, only the lower part arpeggiates in Split.
- Arpeggiator steps no longer skip notes; the TEMPO knob works in the Standalone app.
- Chopper Cat plays at a normal level across the keyboard.

## Done in 0.2.2
- App icon on macOS, Windows and Linux (app, installers, shortcuts, VST3 bundle where the system shows one).
- Computer keys play like Ableton Live: A to ' for white keys, W E T Y U O P for black keys, Z and X octave down and up, C and V velocity.
- macOS install page (docs/macos-install.md): a download in Terminal with curl adds no warning.

## Done in 0.2.3
- Computer keys start at C4 (MIDI 60), like Ableton Live.
- One zip with everything (JPurrr-8000-v0.2.3.zip): INSTALL.txt, LICENSE, SHA256SUMS, manual PDF and the linux, macos and windows folders. The separate downloads stay.

## Done in 0.3.0
- Factory bank A grows from 51 to 112 sounds (slots 52 to 112 are new, slots 1 to 51 keep their place and order): 13 FM bells and mallets, uplifting trance leads, plucks and arps, pads and strings, offbeat and rolling basses, acid, rave stabs and growls, brass, keys, FX risers and drops, and a few tuned drum sounds.
- Yarn Bell is now a real FM bell: OSC 1 sine carrier, OSC 2 triangle modulator at an odd pitch ratio, and the pitch envelope sent to X-MOD DEPTH (LFO 1 + ENV DEST = X-MOD) so the FM index decays and the tail turns into a clean sine. The other FM sounds (Crystal Bell, Tubular Chime, Wood Mallet, Vibe Bar, Kalimba Cat, Music Box Cat, Pan Mallet, Glock Sparkle, Temple Gong, Bell Choir, Ice Chimes, Tine Keys) use the same idea; Glock Sparkle, Temple Gong and Ice Chimes add RING.
- Every new sound is level matched: peak between -12 and -3 dBFS on C2, C4 and C6 (velocity 100), no clipping, no NaN, no DC. `tests/test_factory.cpp` renders the whole bank on those three notes in `sh tests/run.sh` and fails when a sound goes out of range or a name is longer than 16 characters, repeated, or one of the first 51 moved.
- `node tools/dump_factory.js` rebuilds `data/factory.json` from the mockup's FACTORY list (the sounds are edited in the mockup, then `python3 tools/gen_params.py`).

- Built-in MIDI player (PLAYER switch in the VOLUME box, next to PREVIEW): a bar above the piano that loops a piece through the current sound. 162 original pieces in 14 groups (uplifting trance melodies an octave low, backings, riffs), BPM 20 to 300 with LOCK, TRANSPOSE -24 to +24, LOAD MIDI FILE (two files of your own kept), EXPORT MIDI (save dialog or drag into the DAW), position bar. The window grows by 48 px while it is on.
- BEND UP and BEND DOWN moved from the CONTROLLER box to the keyboard strip, next to the BEND wheel.

## Done in 0.3.1
- Sound engine options behind a gear button in the top bar (Settings dialog, mockup v3.9): oscillator style CLASSIC (raw Super Saw like the original, default) or CLEAN (band limited), anti-aliasing STANDARD (2 point, default) or HIGH (4 point), oversampling AUTO (2x below 80 kHz, default), 1x, 2x or 4x. Plugin settings in `settings.json`, not saved with sounds; the defaults keep every sound exactly as it was. Measured aliasing and CPU are in the manual and in `docs/engine-check-jp8000.md`.
- Hardware facts checked against the Service Notes: Toshiba gate arrays in the DSP, NEC uPD63200 DAC, 67.7376 MHz crystal; the internal oscillator rate is not verified.
- New headless test `jpurrr_enginecheck` (settings round trip, fallback to defaults, the processor passes the options to the synth).
- Fixed the docs: the PLAYER switch is in the VOLUME box next to PREVIEW, not in the CONTROLLER box.

## Done in 0.3.6
- Window: the layout was measured from the mockup at 72 percent in 0.3.4, so the controls sat in the left part and overlapped. Measured again; the tools now stop when the size is wrong.
- No footer strip, newer cat head with its detuned copies.

## Done in 0.3.5
- Linux: JPurrr-8000-Setup, one file to double click (plugin, app, manual, DAWs installed as a Flatpak). No sound changes.

## Done in 0.3.4
- Filter TYPE is now a drop down menu with 10 types: HPF, BPF, LPF (JP-8000), NOTCH, PEAK, and the extras MOOG LADDER, ACID, SCREAMER, FORMANT, COMB. Exported to the JP-8000 as LPF with a note. Mockup v3.15 has the same menu and preview sound (Web Audio approximations).
- SAW HP: SOFT (one pole at 0.8 x pitch, every earlier sound) or STEEP (2 pole Butterworth at the pitch, Szabo). Both Super Saw stacks.
- Resonance: unchanged up to about 80 % of the knob; the top is softened so HPF, BPF, LPF, NOTCH and PEAK never ring on their own, and it eases off above 3 kHz cutoff (less whistle on high notes). Factory sounds with the resonance near the top ring a little less than before.
- Built-in player: new group "Trance, hands up and hardcore leads" (18 hooks from the Studio 87 grid notes); sharps enforced in every piece name.
- Release: the macOS disk image step retries when the runner says "Resource busy".
- SW 2 and SW 3 now differ in more than brightness: SW 2 is tighter and punchier (15% narrower detune, stronger centre saw, -3 dB low shelf at 160 Hz); SW 3 is fatter and heavier (15% wider detune, +4 dB low shelf at 130 Hz, 1.5x saturation drive). SW 1 is unchanged. Mockup preview has the same changes.
- Melody generator and the 22 piece names show only sharps (C#, D#, F#, G#, A#), no flats, in the plugin and the mockup.
- The mockup page is clean for the GitHub website (no description texts) and fits the window to the page width on load.

## Done in 0.3.3
- The mockup preview also has the filter input peak rounding (SW 1) and the extra headroom (SW 2 and SW 3), like the plugin; modelled for the SUPER SAW waveform only.
- Mockup v3.12 preview now sounds like the plugin for SW 2 and SW 3 (same shelves and levels), and the SUPER SAW TYPE tooltip no longer says the preview sounds the same.

## Done in 0.3.2
- SUPER SAW TYPE on OSC 1 (mockup v3.12): SW 1 is our own Super Saw (default, every earlier sound stays the same), SW 2 is a voicing fitted to a JE-8086 recording (brighter top end, spikier waves), SW 3 is the thick voicing fitted to a Jup-8000 V patch (less low end, more treble). Same detune and mix, tone only. SysEx export writes the normal Super Saw with a warning. The fit is by tone curve against recordings, not a circuit model.

## Next
- Level the first 51 factory sounds: 48 of them peak below -12 dBFS on at least one of C2, C4 and C6 and Zap Whisker is the quietest (-37 dBFS at its loudest note); they were left untouched in 0.3.0 (the new sounds sit around -9 dBFS, so they are a few dB louder).
- Check the three enum orders (OSC1 waveform, Multi-FX type, Delay type) and the SysEx exports on real hardware.
- Arturia export.
- Engine check against the JP-8000 manual is done (docs/engine-check-jp8000.md). Still open from it: effects per part (the effects section is still one effect for both parts and follows the UPPER sound), arpeggiator beat patterns beyond the first six (the manuals print only their names), velocity behaviour, a listening check of the "not confirmed" rows.
- Voice modulator and external input processing.
- RPS recording and ROM patterns, Motion recording.
- Measure the sound against hardware recordings; tune the chorus, phaser and flanger designs.
- Other formats (CLAP, AU) and a Flatpak.

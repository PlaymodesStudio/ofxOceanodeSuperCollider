# TRANSCENDANCE WASP reference

Listen.wav plays WASP #2, #3, #4, then WASP (FM), four seconds per part.
The listening folder has peak-scaled 24-bit versions of each full part.
The other WAVs are raw 32-bit float stereo, 44100 Hz. Use at least 15 dB
of attenuation for playback of the raw files. Peaks exceed 0 dBFS.
The host preserves the engine output without clipping or limiting.

The original TRANSCENDANCE4 project supplies all four 169-byte states and
the pattern notes. Channels 15–17 have identical state bytes. Channel 18
uses FM. Parts use the reconstructed 64-beat playlist at 175 BPM plus a
3-second release tail. Timing, duration, key and velocity are replayed.
FL mixer effects, automation, note-specific pan and filter modifiers,
and channel settings outside WASP are excluded. This is a dry engine
reference, not the finished MP3 or a native FL Studio bounce.

Each notes file plays MIDI 29, 41, 53 and 65, one second on, two seconds
off, velocity 100/128. Probes use WASP #2. Repeat uses the unchanged state,
nodist disables distortion, nolfo zeros LFO 1 amount, single disables dual
voice and static combines those three edits. Repeated notes can vary
between instances. Compare envelopes and spectra before comparing samples.

## Rebuild on macOS

Use the 32-bit FL Studio 11.1.1 Plugins/Fruity/Generators/Wasp folder
under output/FL11 and place Microsoft's 32-bit MFC42.dll beside the engine.
The local reference uses Whisky Wine 7.7 with a dedicated prefix and
LLVM-MinGW 20261202. No FL installation or font cache is needed for the
engine. The editor failed under Wine. Launch only the engine host.

From the repo root, set REWASP to a checkout of Mickey Perry's MIT-licensed
[ReWasp](https://github.com/MickeyFLStudio/rewasp/tree/6c66f3a2caad52ed464b30daba8bcebed60e8665),
FLP to the extracted legacy project, WINE to the Whisky wine64 executable
and WINEPREFIX to the temporary prefix. Use the existing reconstruction
Python environment and generated output/TRANSCENDANCE/source/recovered.json.

```sh
i686-w64-mingw32-clang++ -static -std=c++17 -O2 -fno-strict-aliasing \
  -I"$REWASP/src" tools/transcendance/wasp_host.cpp "$REWASP/src/flhost.cpp" \
  -lole32 -luser32 -o output/FL11/wasp_ref.exe
python3 tools/transcendance/wasp_scores.py "$FLP"
(cd output/FL11 && "$WINE" wasp_ref.exe n15 n18 n16 n17 p15 p18 p16 p17 repeat nodist nolfo single static)
python3 tools/transcendance/wasp_scores.py
```

The audio engine DLL has an empty SaveRestoreState and ProcessParam writes
even on a read request. The host supplies the 41 ordered controls directly.
The .params logs record the engine's control names and the values sent.
The generator checks the original state against the recovered JSON and
the exporter checks the logs and lossless WAV round-trip. No independent
parameter readback is available. The editor version and link flag are
excluded from the 41 sound controls.

## Compare the native engine

Build ugens/OceanodeWasp/build.sh with the SuperCollider source path.
Run prepare.py on the generated package, then use Python with NumPy and
soundfile to run tools/transcendance/compare_wasp.py p15 p18. The dry
comparison in output/WaspBox-comparison/Listen.wav alternates four seconds
of the original and the native output for each part. Each take is separately
peak normalized. The earlier reference-only Listen.wav is a separate file.
The optional legacy baseline reads /tmp/transcendance/wasp-efficient/0/Wasp.

The native engine generates its tables on load and skips inactive voices.
The comparison uses RMS envelope correlation over 2048-sample frames
and mean absolute error across 13 normalized spectral bands. Neither
measure establishes phase or waveform identity. Noise, LFO phase, filter
response and FM remain approximate. Other presets have less coverage.
Run check_expression.py with the second preset's timeline.json to test
overlapping notes, persistence and imported lanes against the timeline addon.

## Per-note cutoff probe

wasp_probe.cpp is wasp_host.cpp with two more columns per score line, FCut
and FRes, and a print of FPD_UseVoiceLevels (the engine answers 1 for both).
Build it like the reference host, against a copy of ReWasp's flhost.cpp in
which FLHost::NoteOn sets lp.FCut and lp.FRes from the globals g_fcut and
g_fres. On a static state, each 1/16 of FCut moved the filter as far as 32
steps of the cutoff control: 512 steps per unit, both ways, until it clips.

## Stage by stage, and the dual voice slip

wasp_ab.py plays the growl state with a few controls overridden on both
engines and prints levels, octave-band spectra and envelopes per note. Saw,
noise, sub, filter, filter envelope and distortion agree within about 1 dB.

Dual Voice did not: in Wasp_Eng one of the two voices runs one host block
longer than the other after every note. The oscillators keep their phase
between notes, so the pair slips apart by one block at each note's pitch and
every later note is combed differently. Two saws with a phase offset fit the
DLL's output exactly, at host blocks of 256 and of 600 samples. WaspVoice
slips its first voice by 256 samples when a note ends. FL's own block size
in 2007 is unknown, and voices are shared out differently in OceanAudio, so
the comb of a given note differs from the original while its kind is the same.
The FM bass is open: with one voice it matches, with Dual its notes after
the first differ (about 2 dB, another beating). Keeping the phases and the
slip with FM on brought the pattern's band error from 2.0 to 0.45 dB but its
level 3.4 dB down and the envelope match from 0.88 to 0.79, so WaspVoice
still starts FM carriers together.

## Cut itself

All four WASP channels have their cut group set to cut itself. wasp_probe.cpp
kills the sounding voices before each note when WASP_CUT is set. With that,
the two dual voices stay in phase on every note that interrupts the last one;
the slip only appears after a voice has ended by itself (a gap of about 0.8 s
with this release). One WaspVoice retriggered does the same: same phases over
a sweep of gaps, and a waveform correlation of 0.98 to 0.998 with the DLL on a
state without noise or LFO. WASP #4 over the first 16 beats, with cut and
per-note cutoff, gives an envelope correlation of 0.997 and the same level.
The earlier p15 to p18 renders and the WASP-reference solos were made without
cut and without per-note cutoff: they are dry engine renders, not FL bounces.

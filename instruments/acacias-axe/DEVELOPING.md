# Acacia's Axe: building and inner workings

What a player needs is in [README.md](README.md). This file is for building and changing
Acacia's Axe: how it is put together, where things are kept, the tools, and what is known
about the AX-80.

Emulation of the Akai AX-80 (1984, 8 voices) as a plugin (VST3, CLAP, standalone). Part of
[LOGAN Interplanetary](../../README.md). Until 14.11.2026 the research ran as "Logans AX", and
the first plugin build of that day was named "Alesia's Axe"; the code's namespace `alesias`
and some file names still carry that name.

Status (14.11.2026): the plugin plays in Cubase; the owner went through all factory presets
and finds them as close to the unit as memory allows. The original firmware runs in
`core/` and plays MIDI. `voice/` models the analog voices. `plugin/` is the DPF plugin: one
fader per program parameter, working the unit's own edit mode. `tools/ax80_trace` writes
what the firmware sends to the voices as CSV, and `tools/ax80_render` writes a WAV. Some
analog values are still guesses ([ROADMAP.md](ROADMAP.md), phases 3-5). The user supplies the ROMs (MAME's `ax80.zip`); none are in the
repository. The research (service manual, schematics, links, notes) is kept outside the
repository in `research/acacias-axe/` of the umbrella folder; `HIER_STARTEN.md` there is the
starting point.

Build the plugin (on the build host; DPF is the submodule `third_party/dpf`):

```
cd plugin
make          # Linux: bin/AcaciasAxe.vst3, .clap, standalone
make win      # Windows, cross-compiled with mingw-w64: bin-win/
```

On Windows, copy `bin-win/*` to `deploy/` and run `tools\install-plugins.ps1` once (it links
the VST3 into Common Files). The plugin looks for MAME's `ax80.zip` (or the loose images) in
`%PROGRAMDATA%\LOGAN Interplanetary\Acacias Axe\roms`, the other folders its status line
names, or `$ACACIAS_AXE_ROMS`; CHOOSE FILE on the panel copies them there.

The display shows a factory program's name as the panel prints it under the number keys
(PERCUSSIVE KEYBOARD 1-6, BRASS 1-4, WOODWIND 1-3, STRINGS 1-3, BASS 1-3, ORGAN 1-5,
SYNTH 1-6, EFFECT 1-2). The unit stores no names for user programs; the plugin keeps them
(in the session and in bank files). A click on a user program's name in the display types a
new one: Enter keeps it, Esc drops it. Writing gives the written program the name of the one
it came from.

A click on the program number (or BROWSE) lays the program browser over the faders. On the
left the sources (Factory, Bank A, Bank B) and the factory programs' groups; in the middle
the programs, two columns of 16 as the number keys: a click plays one, the pencil on a user
program renames it; the search field finds names and numbers in all 96. On the right what
can be done: write the sound to a slot, rename it, open and save bank files, make banks A
and B the default for new instances, and the tape. WRITE (in the header, or "Write to slot")
shows banks A and B: the slot clicked gets the sound heard, as the unit's WRITE and a number
key. Esc steps back (search, writing, browser). The cursor keys up and down step through
the programs as the arrows beside the display do; in the browser through the programs it
lists. What the firmware sees is unchanged: it gets
the same keys as before.

The faders have no caps: as on the unit, a red line under a fader marks the parameter last
touched (the first one at the start). A fader being moved takes over the display: its value,
number and name, until 5 s after it is let go.

The pots left of the faders are the unit's own A/D inputs (IC2): TUNE (±50 cent) is AN7, the
firmware reads it and moves every divisor; PITCH BEND is AN2 (the bend range, 0-12
semitones), MODULATION AN5 (the mod wheel's depth). The mod lever AN3 stays at rest (0xFF);
MIDI's mod wheel (CC1) adds to it in the firmware. M.WHEEL OSC and VCF are the unit's two
membrane keys (8279 codes 0x22/0x24, VV:0A bits 7/6); the plugin sets the bits directly
(host parameters "Mod wheel to OSC/VCF"), so that edit or tape mode cannot swallow a key.
OUTPUT is the plugin's volume (host parameter "Volume"). DUAL (in the bar at the bottom; the host's
parameter "Dual") runs a second unit, firmware and voices, on the right channel. It gets
everything the first one gets (MIDI, programs, edits, writes, banks). It differs by its
power-on moment, its master crystal, its parts (`Tuning::unitSeed` in `voice/`) and its
tune: the first unit plays 3 cent flat, the second 3 cent sharp. Switched on while playing,
it boots on the worker, then takes the first unit's banks, program, edits and held keys;
the right channel fades over. ROADMAP.md, phase 4, has the details.

Banks A and B (the 64 user programs, written with WRITE) are kept in the host's session with
the rest of the battery RAM. The browser saves them to a file and loads them back
(`.axbank`, format in `plugin/AxeShared.hpp`; a battery-RAM image of 4 KB loads too).
"Use for new instances" writes them to `default.axbank` in
`%APPDATA%\LOGAN Interplanetary\Acacias Axe` (`~/.config/...` on Linux): every instance
without a session of its own starts with it. The folder last used for bank files is kept in
`folders.txt` there.

The browser's tape actions run the unit's own cassette routines on banks A and B, with WAV files for the tape:
Load (a recording of an AX-80 tape: any rate, 8-32 bit or float, mono or stereo), Verify
(the unit compares the tape with its banks: "good" or "Err-") and Save (what the unit writes,
59.5 s, 44.1 kHz mono). The routines run on a second unit (the core alone, set up with the
playing unit's battery RAM) as fast as the computer allows, about 20 times real time; the
playing unit plays on, edits included. A load or verify first shows "REWINDING TAPE, please
wait" (a dot more each second), from the moment the file dialog closes (on Windows the
dialog answers only seconds later in a folder of WAV files), until the tape's leader (about 10 s of tape) is past; then
the display shows the second unit's LEDs and the progress. A loaded tape's programs then go to the playing unit as a bank
file's do. A load always takes the first file on the tape. A failed or stopped load leaves
banks A and B as they were. A tape has no names, so a load clears them.

`build-core/ax80_tape save|load|verify mask.bin ax-80k.ic4 ...` does the same offline (see
its first lines).

Build, trace and render the core alone (Linux; the MAME sources it needs are in `core/mame/`):

```
bash tools/build_core.sh
build-core/ax80_trace mask.bin ax-80k.ic4 score.txt 3 out.csv
build-core/ax80_render mask.bin ax-80k.ic4 score.txt 3 out.wav
```

`AX80_TUNE="mixerDrive=2,resMax=4"` overrides the analog guesses in `voice/ax80_voice.h`.

A score line is `<seconds> <hex MIDI bytes>`, e.g. `1.0 90 3c 64`; `<seconds> key 2e`
presses a panel key, `<seconds> an 6 80` sets an A/D input (`tools/common/ax80_score.h`). Programs 00-1F are the 32
factory presets in the EPROM. Stock firmware ignores SysEx.

## CI and releases

`.github/workflows/build.yml` (copied from Ostrich != Emu) builds Acacia's Axe on GitHub for
Linux and Windows, runs a smoke test without ROMs and packs the zips; its steps are the
scripts in `tools/ci/`, which run on the build host as well. What is particular to this
instrument is in `ci/`: `ci.conf`, `licenses.sh` and `release-text.sh` (INSTALL.txt and the
release notes; what is new in a version goes to `ci/changes/<version>.md`).

| Event | What runs |
|---|---|
| push to `main` | the build, if anything outside Markdown changed here or outside `instruments/` |
| tag `acacias-axe-preview-1.2.3` | the build and the release notes, no release (the dry run) |
| tag `acacias-axe-v1.2.3` | the build, then a GitHub release with the zips |

A release: raise `d_version` in `plugin/AxePlugin.cpp`, point the README's download link at
the new tag, write `ci/changes/<version>.md`, commit, then tag and push the tag. The version
in the tag must be the one in the source, or the run fails.

## What is known so far

- The voice is analog: one CEM3372 per voice (mixer, 4-pole low-pass, VCA), sawtooth shaping
  with NJM4558, sub-oscillator from flip-flops, shared high-pass/output stage (BA6110).
- Pitch comes from digital counters (µPD8253), controlled by two µPD7811 processors. This part is
  digital, which makes the AX-80 a hybrid: firmware plus analog voices.
- MAME has an incomplete AX-80 driver (no sound) and models of the µPD7811, 8253, 8255, 8279 and
  the CEM3372. Ostrich 220 in the sibling project already builds on our MAME fork.

## Findings of 14.11.2026 (service manual block diagrams, MAME source, links)

- **The firmware makes the control voltages.** One D/A converter on the CPU board feeds 40
  sample-and-hold channels on the voice board through five TC4051 multiplexers. Four
  multiplexers serve per-voice CVs (2 x sawtooth slope "KB-CV", VCF, VCA = 32 channels). One
  serves CVs shared by all voices (pulse width, DCO1 and DCO2 mix level, resonance, high-pass).
  So the envelopes, LFOs, key tracking and velocity are software, refreshed at the S/H rate.
  The block diagram labels the per-voice and shared VCF/HPF lines confusingly. Check them
  against the voice schematic in the high-resolution scan.
- **The DCOs work like this.** The 6.5548 MHz master clock goes through an octave divider
  (16'/8'/4') into 16 of the 18 8253 counters (2 per voice). The counter output resets a
  NJM4558 ramp generator, whose slope follows the KB-CV so that the amplitude stays constant
  over the keyboard. A comparator ("slice") derives the pulse, and CD4011 gates shape it. Hard
  and soft sync/cross-modulation switch DCO2 against DCO1. A CD4013 flip-flop makes the sub
  oscillator from DCO1. Pitch modulation (LFO, EG to DCO2, bend) means the CPU rewrites the
  counter divisors, so it is stepped.
- **The rest of the voice:** CEM3372 (two input VCAs as mixer, 4-pole LPF, VCA), then a
  buffer. All 8 voices are summed into a high-pass (BA6110), then the output.
- **ROMs:** MAME's set `ax80.zip` holds the µPD7811 mask ROM (4 KB, used by both CPUs) and
  the program EPROM in revisions I, K and L (8 KB each). The revisions pair with CEM3372 B, C
  and D. Bob Grieb's (tauntek) I2/K2/L2 update adds SysEx and other features. It is licensed
  and not ours to ship. The factory RAM presets exist as SysEx files.
- **MAME's CEM3372** (m1macrophage, BSD-3-Clause) is a TPT/ZDF 4-pole with a tanh at the
  input. Cutoff is 19 mV/oct. Resonance is linear in its CV, with self-oscillation at 2.8 V
  (TODO in the source). The drive is a guess (TODO).
- **Sound references:** there is no unit to measure. Instead there are:
  - publicsamples/Akai-AX80: public domain multisamples of 41 user patches, 4 velocity layers
    per key, about 1.5 GB in the release;
  - demo videos (e.g. Valmont, "17 more great sounds", 2023);
  - the factory preset tape (WAV);
  - the owner's own recordings from the 1980s.
  Demos of factory presets are the best A/B targets: their patch data is known.

## Decisions

- 14.11.2026: run the AX-80's own firmware and model the analog voice. The plan is in
  [ROADMAP.md](ROADMAP.md), the hardware in [analysis/HARDWARE.md](analysis/HARDWARE.md).
- Framework: DPF, like the Ostrich instruments (favourite, confirm before the plugin phase).
- The owner's 1980s recordings (songs, 4-track and cassette, digitised much later) are a
  personal listening reference only; nothing is measured from them.

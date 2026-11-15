# Acacia's Axe

An emulation of the **Akai AX-80** (1984), the eight-voice polysynth with the long row of
faders, as a VST3/CLAP plugin and a standalone program. A non-commercial fan project, part of
[LOGAN Interplanetary](../../README.md).

The AX-80 is a hybrid: two processors run the show (envelopes, LFOs, keyboard, the counters
that make the pitch) and every voice sounds through an analog CEM3372 filter and amplifier.
Acacia's Axe runs the unit's **original firmware** on emulated processors and models the
analog voices after the schematics. Everything the firmware does comes along by itself: its
envelopes and LFOs with their steps and quirks, the 32 factory programs, banks A and B, even
the cassette interface.

![Acacia's Axe: the faders of the AX-80's program, the display and the unit's four pots](docs/panel.png)

![The program browser: factory programs by type, banks A and B, search, and what to do with a sound](docs/browser.png)

You need your own ROM images. **This repository contains no Akai data and never will.**

**[Download Acacia's Axe](https://github.com/Helge666/logan-interplanetary/releases/tag/acacias-axe-v0.2.0)**
(Windows and Linux zips), or build it from source ([DEVELOPING.md](DEVELOPING.md)).

**Status: 0.1.0, early.** It plays and the factory programs sound right to an ear that knew
the unit, but some analog values are still estimates.

## What it does

- **The AX-80 itself:** the 32 factory programs and the 64 user programs of banks A and B,
  played over MIDI. The battery-backed memory is saved with the host session.
- **One fader per parameter**, as on the unit's panel. A fader being moved shows its name and
  value in the display.
- **A program browser** over the faders: factory programs by type, banks A and B, a search,
  and the actions: write the sound to a slot, rename it, bank files, tape.
- **Names for your programs.** The unit has none; the plugin keeps them with the session and
  in bank files.
- **Bank files** (`.axbank`) for banks A and B, and a default bank for new instances.
- **The cassette interface**, with WAV files for tapes: load an old AX-80 tape recording,
  verify it, or save your banks to a tape the real unit can read. The unit's own routines
  do it, about 20 times faster than real time.
- **DUAL** (not on the unit): a second AX-80 on the right channel, for the width of two
  units side by side. It has parts of its own, a crystal a little off, was switched on at
  another moment, and is tuned 3 cents sharp while the first is 3 cents flat. It plays
  what the first one plays. It takes twice the CPU, and summed to mono some sounds turn a
  little hollow, as two real units would.

Formats: VST3, CLAP and a standalone program on Windows (64-bit); VST3, CLAP and a JACK
standalone on Linux. No macOS build.

## Installing (Windows)

1. On the release page, under *Assets*, download `AcaciasAxe-Windows.zip` and unpack it.
   Its `INSTALL.txt` also covers the standalone program and Linux.
2. Copy `AcaciasAxe.vst3` to `C:\Program Files\Common Files\VST3\`, or `AcaciasAxe.clap` to
   `C:\Program Files\Common Files\CLAP\`.
3. Load Acacia's Axe in your DAW (or start `AcaciasAxe.exe`). The first time, it asks for
   the ROM images: click **CHOOSE FILE** and pick MAME's `ax80.zip` (or the loose images).
   They are copied to `C:\ProgramData\LOGAN Interplanetary\Acacias Axe\roms\`, and the unit
   starts. The status line under the panel says which ROMs it found.

## Playing

- **The pots** left of the faders are the unit's own (drag up and down, double-click for
  the default; the display shows the value):
  - **TUNE**: ±50 cents.
  - **OUTPUT**: the volume, -40 to +12 dB.
  - **PITCH BEND**: how far the pitch wheel bends, 0 to 12 semitones (default 2).
  - **MODULATION**: how deep the mod wheel goes, 0 to 100 % (default 50).
- **M.WHEEL OSC / M.WHEEL VCF**, the two keys under the pots, are the unit's too: the mod
  wheel deepens the LFO on the oscillators (vibrato), on the filter, or both. A red frame
  means on. On the unit both are off after power-on; here OSC starts on, so that the mod
  wheel does something at once.
- **DUAL**, at the bottom of the panel: on and off at any time; notes held go on.
- **Programs:** the arrows beside the display, or the cursor keys up and down, step through
  them. A click on the program number opens the browser; a click on a program there plays it.
- **Writing a sound:** WRITE, then click the slot in bank A or B. Esc cancels.
- **Naming:** click a user program's name in the display (or the pencil in the browser) and
  type. Enter keeps it, Esc drops it.
- **Tape:** in the browser, *Load from tape*, *Verify tape* or *Save to tape*. A load always
  takes the first file on the tape and replaces banks A and B (a failed one leaves them as
  they were).

Keys go to the plugin once you have clicked into its panel; keys with Ctrl, Alt or the
Windows key are left to the DAW.

## Known limitations

- **Tested:** the Windows VST3 in Cubase. The CLAP, the standalone programs and all Linux
  builds build but have seen little or no use. Reports welcome.
- Some analog values (filter drive, resonance range and more) are estimates, judged by ear;
  there was no unit to measure.
- Two instances of the plugin panned apart sound alike (the model is deterministic): for
  stereo, use DUAL.
- Names with umlauts and other characters beyond ASCII cannot be typed in the VST3 (DPF's
  VST3 wrapper drops them); the CLAP and the standalone take them.
- The stock firmware ignores SysEx, so the plugin does too.

## Origin and thanks

- **MAME** and its developers: the µPD7811 CPU emulation both of the unit's processors run
  on, and MAME's AX-80 driver and m1macrophage's CEM3372 model, which showed the way.
- **DPF** by falkTX and contributors, the plugin framework, from our fork
  [Helge666/DPF](https://github.com/Helge666/DPF) (branch `logan`).
- The sibling project [Ostrich != Emu](https://github.com/Helge666/ostrich-not-emu), whose
  plugins lent Acacia's Axe its building blocks.

How it is built and what is known about the hardware: [DEVELOPING.md](DEVELOPING.md),
[analysis/HARDWARE.md](analysis/HARDWARE.md), [ROADMAP.md](ROADMAP.md).

## Licences

- The emulation core (`core/`, with the MAME sources it needs), the voice model (`voice/`)
  and the tools: BSD-3-Clause, as MAME, so that findings can flow back.
- The plugin (`plugin/`): GPL-3.0-or-later.

"Akai" and "AX-80" are trademarks of their owners. This project is not affiliated with Akai.

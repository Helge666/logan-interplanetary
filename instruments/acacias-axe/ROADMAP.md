# Acacia's Axe: roadmap

Decided 14.11.2026: **the AX-80's own firmware runs; the analog voice is modelled.** The
firmware makes everything that reaches the voice as a control voltage or a counter value, so
envelopes, LFOs and patch data are exact. The model does the rest: ramps, sync, sub
oscillator, CEM3372, high-pass. The user supplies the ROMs (MAME's `ax80.zip`), as with the
Ostrich instruments.

Each phase ends with a check that can fail.

1. **Hardware map** (done 14.11.2026): [analysis/HARDWARE.md](analysis/HARDWARE.md).
   - Settled: I/O addresses, the CV path (16-bit D/A, S/H address, strobe), the multiplexer
     and counter assignment, the component values of one voice.
   - Left for the trace in phase 2 (marked "open" there):
     - the D/A scale;
     - the order of the shared CVs;
     - what IC25's counters 1/2 do.
2. **Firmware core, no sound** (check passed 14.11.2026). `core/` (AX80Core) runs both
   µPD7811s on MAME's core without the MAME framework. `core/compat/` is copied from
   Ostrich 220 and extended. The 8253s, IC9, the CPU latch and the 40 S/H registers are
   modelled. `tools/build_core.sh` builds it and `tools/ax80_trace` (score in, CSV out).
   - Done: MIDI in. Factory preset 6 plays C4 at the right divisor, with the vibrato LFO,
     the PW sweep, and the VCA/VCF envelopes, release included
     ([analysis/HARDWARE.md](analysis/HARDWARE.md), "Firmware behaviour").
   - Left:
     - the key matrix and wheels (IC1 reads "no key" now);
     - the 8279's display side (its writes come out as events, nothing reads them).
   - Done in phase 4: the 8279's key FIFO (`key_in`), IC2's A/D inputs (`set_analog`), no
     allocation while running (fixed queues), the MAME sources in `core/mame/`.
   - Settled in phase 3: the waveform-switch bits, the octave clock (IC2 port B), the
     shared-CV order, IC25 counters 1/2 (unused). MIDI reception was rewritten: the old
     line model lost about one byte in five.
3. **Voice model, offline** (first version 14.11.2026). `voice/` (AX80Voices) turns the
   core's events into sound:
   - Path: counters → ramps → slice / sub / hard sync → switches → CEM3372 (mixer VCAs,
     4-pole ZDF low-pass, linear VCA) → sum → BA6110 high-pass.
   - Runs at 4x the output rate, with polyBLEP edges.
   - Not ported from MAME: the CEM3372 model is not in our MAME fork.
   - `tools/ax80_render` renders a score to WAV (about 10x real time with the firmware).
   - All 32 factory presets render; a first listening file is in
     `work/acacias-axe/phase3/`.
   - Checked against the publicsamples recordings (downloaded to `research/`): tuning, ramp
     direction, resonance ringing. Their patch data is unknown, so they can't calibrate
     levels.
   - Calibrated: the filter scale, from the service manual's resonance adjustment (233 Hz).
     The model reproduces it.
   - Still guesses, collected in `Tuning`: mixer taper and drive, sub level, HPF range.
   - Soft sync is not modelled yet (it plays as hard sync).
4. **Plugin** (first build 14.11.2026). DPF like the Ostrich instruments: CLAP and VST3,
   Windows and Linux, standalone. Core and voice run in real time (about 22 % of one core
   for 8 voices on kk2). `plugin/`, built with `make` and `make win` on kk2.
   - The faders work the firmware's own edit mode: EDIT, the parameter, the PARA pot
     (analysis/HARDWARE.md, "Panel"). A value lands within about 15 ms.
   - The session keeps the battery RAM and the edit buffer (program + 45 bytes); a restore
     boots, selects the program and replays the edits.
   - Checked headless with `shared/tools/ostrich_clap_render.c`: boot, notes, a fader,
     save and restore, bank files (`--load-at` sends the panel's state). In Cubase
     (owner, 14.11.2026): plays; all factory presets as close as memory allows.
   - Bank files (14.11.2026): BANK saves and loads A and B as `.axbank`; a default bank
     for new instances. The factory programs' names (printed on the panel) in the display.
   - Names for user programs (14.11.2026), typed in the display, kept in the session and
     in `.axbank` files (a NAMES trailer: the file and its names never come apart, so no
     hash is needed). Fader caps replaced by the unit's red mark under the last one touched
     (owner, 15.11.2026: they stay).
   - CPU: about 22-23 % of one Ryzen 7 5700X core, almost the same with 8 notes held or
     none (all 8 voices are always computed).
   - DUAL (15.11.2026, owner: "generell sehr gut"; summed to mono some sounds turn a
     little hollow, as expected): a second unit (firmware and voices) on the right channel.
     It differs by its power-on moment (0-2 s earlier: LFOs, envelope ticks, the 15 ms CV
     refresh and so the counter phases at note on fall elsewhere), its master crystal
     (+-15..60 ppm), its parts (Tuning::unitSeed: noise, sub flip-flops at power-on,
     ramp slopes, slice level, CEM3372 cutoff and gain; the spreads are guesses) and its
     TUNE: the first unit -3 cent, the second +3 (owner). New values each time it is
     switched on. Same MIDI, programs, edits, writes, banks; switched on while playing it
     takes the first unit's banks, program, edits and held keys, and the right channel fades
     over in 0.1 s. Twice the CPU (headless: 5.4 s against 10.1 s for 20 s).  Not yet: the
     CPU's own crystal (12 MHz) is the same in both.
   - TUNE (15.11.2026): a knob, the unit's pot on IC2 AN7. The firmware reads it all the
     time: 0x00 -50.0 cent, 0x80 -0.1, 0xFF +49.2 (C4, rev. K). Its 0 is now in tune; before,
     the A/D sat at 0x70 (the 2.2 V the schematic gives), 6 cent flat: sessions saved before
     sound 6 cent higher now.
   - Pots and wheels (15.11.2026, layout from the owner's sketch): a column of the unit's
     four pots left of the first row, which moved right to end where the second does; the
     panel is 1144 wide now (was 1240), the faders unchanged. TUNE, OUTPUT (the volume),
     PITCH BEND (AN2, the bend range: 0x40 3 semitones, 0x80 6, 0xFF 12, for MIDI's bend
     and the lever alike) and MODULATION (AN5, the mod wheel's depth). Under them the
     unit's membrane keys M.WHEEL OSC and VCF (red frame instead of the unit's LED). The
     firmware: modulation = min(255, (AN3 ^ 0xFF) + CC1 * 2) * AN5 / 256 goes to the DCOs'
     LFO depth only with VV:0A bit 7 (OSC), to the VCF's with bit 6 (VCF); both off after
     power-on. Checked headless: bend range 2 gives +199 cent, 12 gives +1199; on program
     05 the vibrato's span is 19 cent without the wheel, 172 with it at 50 %, 308 at 100 %,
     19 with M.WHEEL OSC off. "AX80" in Arial where the system has it (Liberation Sans on
     Linux), else in DejaVu Sans; Arial is not shipped.
   - Tape (14.11.2026): TAPE loads, verifies and saves banks A and B as WAV through the
     unit's own routines (analysis/HARDWARE.md "Tape"). Checked: the Jexus tape loads; a
     save loads and verifies again (revisions I, K, L); headless in the plugin. The jobs
     run on a second core (no voices) at about 20 times real time (owner, 15.11.2026: faster
     please). Not yet: choosing a file number (a load takes the first file).
   - A fader being moved shows its value and name in the display, 5 s after it is let go.
   - Names typed under VST3 (Cubase): DPF hands keys to the UI with an empty text; the UI
     now makes the text from the character.  Characters beyond ASCII (umlauts) never arrive
     there: DPF's VST3 wrapper drops them (DistrhoUIVST3.cpp, keychar < 0x7f); CLAP and the
     standalone get them.
   - Program browser (15.11.2026, owner chose the overlay): over the faders, sources and
     factory groups, two columns of 16, search, rename in the list, write to a slot, bank
     files and tape as actions. Replaces the WRITE/BANK/TAPE drop-down lists; the header
     keeps WRITE and BROWSE. Owner, 15.11.2026: "sehr gut und modern".
   - Tape load and verify show "REWINDING TAPE, please wait" until the leader is past (owner:
     a load seemed to hang for 2-3 s). The five Jexus tapes load to five different banks
     (offline and in the plugin, byte for byte the same); from one tape to the next only
     9-20 of the 64 programs change, so many slots sound the same.
   - The 2-3 s were before the plugin heard of the file: Windows' GetOpenFileNameW (DPF, on
     its own thread) returns late. The UI now watches the dialog's window (DialogWatch.cpp)
     and shows REWINDING at once. A fix in DPF (COM set up on the dialog thread?) is for
     the owner to decide. Cursor up/down step programs (owner, 15.11.2026).
   - Fixed: under CLAP, DPF hands every MIDI message over as 3 bytes; a program change's
     third byte reached the firmware as a second program change (to 0). The plugin now cuts
     each message to its length.
   - Left: the function keys (MIDI channel, KEY TRANS, CHORD MEMORY, HOLD); telling the
     host about value changes the firmware makes.
   - The panel's look stays as it is (owner, 14.11.2026: it stands on its own); details may
     follow.
   - Panel (owner, 14.11.2026): not a 1:1 copy. The AX-80 shows each parameter as a bar
     graph and sets the selected one with a knob. That maps well onto vertical faders, one
     per parameter, whose look can be refined later.
   - Patches: stock firmware has no SysEx, and the I2/K2/L2 update is not ours to use.
     - The plugin state holds the battery-RAM image, which has all 64 user programs.
       Single programs can be read and written there directly (45 bytes at
       0xB800 + 45 x n). Bank files carry them between sessions (done, see above).
     - The tape interface (done, see above): the firmware loads tape dumps (WAV) itself.
       Five WAVs of free patches (Jexus) to try it with are in
       `research/acacias-axe/Akai_AX_80/`.
5. **Tuning by ear.** A/B files against demos of factory presets and the publicsamples set. The
   owner's own recordings from the 1980s are for listening only, not for measuring.

Open:
- Which ROM/CEM revision is the default (MAME uses K; the plugin tries K, L, I).

Fixed (14.11.2026, never change): VST3 brand/plugin `LgIp`/`LAx8`, CLAP id
`de.logan-interplanetary.acacias-axe`, URI `urn:logan-interplanetary:acacias-axe`, the state
keys `nvram`, `session`, `uisize`, and the parameter order in `plugin/AxeShared.hpp`.

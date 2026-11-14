# Alesia's Axe: roadmap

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
     - an 8279 model for the panel and display;
     - real-time safety (the core allocates per event);
     - MAME's source comes from the Ostrich checkout on kk2 (`MAME=`), not from this
       repository yet.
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
     `work/alesias-axe/phase3/`.
   - Checked against the publicsamples recordings (downloaded to `research/`): tuning, ramp
     direction, resonance ringing. Their patch data is unknown, so they can't calibrate
     levels.
   - Calibrated: the filter scale, from the service manual's resonance adjustment (233 Hz).
     The model reproduces it.
   - Still guesses, collected in `Tuning`: mixer taper and drive, sub level, HPF range.
   - Soft sync is not modelled yet (it plays as hard sync).
4. **Plugin.** DPF like the Ostrich instruments: CLAP and VST3, Windows and Linux, standalone.
   Core and voice run in real time.
   - Panel (owner, 14.11.2026): not a 1:1 copy. The AX-80 shows each parameter as a bar
     graph and sets the selected one with a knob. That maps well onto vertical faders, one
     per parameter, whose look can be refined later.
   - Patches: stock firmware has no SysEx, and the I2/K2/L2 update is not ours to use.
     - The plugin state holds the battery-RAM image, which has all 64 user programs.
       Single programs can be read and written there directly (45 bytes at
       0xB800 + 45 x n).
     - The cassette interface could later load and save patch files, and maybe original tape
       dumps (WAV). The bits could be taken before they become audio. Owner's idea, to be
       checked when the plugin exists.
5. **Tuning by ear.** A/B files against demos of factory presets and the publicsamples set. The
   owner's own recordings from the 1980s are for listening only, not for measuring.

Open:
- Which ROM/CEM revision is the default (MAME uses K).
- Plugin codes (VST3 class id, CLAP id): fixed once, before the first build.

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
     - the bit order of the waveform switches;
     - the D/A scale and the shared-CV order;
     - IC25 counters 1/2;
     - real-time safety (the core allocates per event);
     - MAME's source comes from the Ostrich checkout on kk2 (`MAME=`), not from this
       repository yet.
3. **Voice model, offline.** Turn the trace into sound: counters → ramps → slice/sync/sub →
   CEM3372 (start from MAME's model) → VCA → sum → HPF.
   - A renderer like `logan_render` (score in, WAV out).
   - Check: static waveforms against the publicsamples recordings.
4. **Plugin.** DPF like the Ostrich instruments: CLAP and VST3, Windows and Linux, standalone.
   Core and voice run in real time. A panel with the display and the parameter keys.
5. **Tuning by ear.** A/B files against demos of factory presets and the publicsamples set. The
   owner's own recordings from the 1980s are for listening only, not for measuring.

Open:
- Which ROM/CEM revision is the default (MAME uses K).
- Plugin codes (VST3 class id, CLAP id): fixed once, before the first build.

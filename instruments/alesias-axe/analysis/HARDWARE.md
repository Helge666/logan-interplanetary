# AX-80 hardware: what the emulation must reproduce

Read from the service manual (CPU schematic 850313A, voice schematic 850314A, block diagrams
850321A/850322A), MAME's `akaiax80.cpp` and the pages linked in the README. The manual itself
stays outside the repository (`research/alesias-axe/`); high-resolution renders of its pages are
in `research/alesias-axe/scan/` (render them again with `pdftoppm -r 300 -f <page> ...`; the
CPU schematic is page 47 of the large scan). Marked **(verify)**: read from the drawing, still to be
confirmed by a firmware trace or the voice schematic.

## CPU board

| Part | Role |
|---|---|
| IC1 µPD7811G-144 | key assigner: scans the keyboard (two contacts per key, velocity), reads wheels and pots on its A/D inputs (bend up/down/width, modulation, mod width, tune, parameter VR). Mask ROM only (PC5 high). |
| IC2 µPD7811G-144 or -119-36 | "program / frequency table": runs the external EPROM IC4 (8 KB, revision I/K/L), MIDI (IC27/IC32 + PC900 opto), CVs, counters, display. |
| IC4 µPD2764 | program EPROM, 0x4000-0x5FFF (mirrored to 0x6000). |
| IC5, IC6 µPD446 | 2 KB RAM each, battery backed (CR2430): patches. |
| IC7 74HC139, IC8 74LS138 | address decoder (A12-A15; A4-A6 for the I/O block). |
| IC9 µPD8255 | "sound data": port A and B drive the D/A converter; port C (PC0-PC6) drives the global waveform switches on the voice board: HARD, SOFT, DCO1 saw, DCO1 pulse, DCO2 saw, DCO2 pulse, SUB. Port B also selects the octave range (with IC18/IC19). |
| IC10 µPD8255, IC11 µPD8279 | fluorescent display and panel keys/LEDs. |
| IC12 74LS373 + IC29/IC30 | latch the address A1-A6 and make STROBE for the voice board's sample-and-holds. |
| IC13-15 TC4050 + resistor networks | the D/A converter: 16 buffered port lines into an R-2R ladder (20k/10k), output "VA". Effective resolution **(verify)**. |
| IC16-19 | master clock: crystal X2 (6.5548 MHz; later 6.5536 MHz) with a 74LS00 oscillator, 74LS293 binary divider, NAND selection = the 16'/8'/4' range. |
| IC20-25 µPD8253 x 6 | 18 counters. 16 make DCO1 and DCO2 of the 8 voices. IC25's other two (P1, P2) gate the clocks of the DCO1 and DCO2 groups (DCQ-1/DCQ-2 through IC17): probably pulse swallowing for fine tune and bend across all voices **(verify)**. |

Per voice, the connectors P13/P14 carry three lines: DCO-1 and DCO-2 from the counters, and
**GATE back from the voice board into a counter's gate input**. So hard sync does not reset an
analog ramp only: the voice board restarts DCO2's counter from DCO1's edge.

MAME's map (main CPU): 8253s at 0x1000-0x105F, 8279 at 0x1060, 8255 IC10 at 0x1070, IC9 at
0x2000/0x2200 (A9 wired to its A1), sample-and-hold steering at 0x3000, EPROM at 0x4000,
RAM at 0x8000 and 0xC000. MAME has not wired any of it (no counter outputs, no ports, no D/A),
and has no address map for IC1.

## Voice board

Per voice (IC1nn = voice 1; voices 2-8 are the same with IC2nn ... IC8nn):

1. **Two ramp generators** (NJM4558 + transistor TR101/TR102): the counter pulse resets an
   integrator. Its slope comes from a per-voice CV ("KB-CV", one per DCO) so that the
   amplitude stays constant over the keyboard. A trimmer sets the sawtooth gain of DCO1. DCO2's
   gain trimmer sits on the shared VA buffer.
2. **Slice**: a comparator turns each ramp into a pulse. The threshold is the pulse width CV.
   Only DCO1 has PWM (the shared "PW" CV).
3. **Wave forming** (CD4011): pulse on or off per DCO (global CTL lines). Saw on or off per DCO through
   analog switches TR103/TR104 (global CTL lines).
4. **Sync/cross-mod** (CD4011 IC103): HARD and SOFT switch how DCO1 feeds DCO2 (and the GATE
   line back to the counter).
5. **Sub oscillator** (CD4013): flip-flop on DCO1, one octave down, square. On or off by CTL.
6. **CEM3372**: input A = DCO1 + sub, input B = DCO2 (each with its own mix-level CV) → 4-pole
   low-pass (cutoff CV pin 15, resonance CV pin 10) → VCA (pin 13) → NJM4558 buffer.

After the voices: the 8 voices are summed into a high-pass (BA6110 + TL082, CV "HPF") and go
to the mono output.

### Control voltages

All voltages come from the single D/A output VA. The voltage passes a buffer (IC8 1/2) and five
CD4051 multiplexers (IC2-IC6), whose address is the latched A1-A3 and whose enable is a 74LS138 on A4-A6,
into TL082 sample-and-holds (IC8-IC26):

| Multiplexer | CVs |
|---|---|
| IC2, IC3 (per voice) | KB-CV for DCO1 and DCO2 (16 S/H) |
| IC5, IC6 (per voice) | VCF cutoff and VCA level (16 S/H) |
| IC4 (shared) | PW, DCO1 level, DCO2 level, resonance, HPF (5 S/H) |

The block diagram labels the per-voice and shared lines for VCF and HPF the other way round.
The count of sample-and-holds (8 per voice CV, one per shared CV) supports the table
**(verify on the voice schematic)**.

So **envelopes, LFOs, key tracking and velocity are all firmware.** They reach the voice as
stepped values, refreshed at the rate at which the firmware cycles through 37 S/H channels,
and they droop between refreshes. Pitch modulation (LFOs, envelope to DCO2, bend) changes the
counter divisors, so it is quantised to the divisor steps.

## ROM revisions

| EPROM | CEM3372 | Note |
|---|---|---|
| I | B | lot 8425/8427 (manual) |
| K | C | MAME's default |
| L | D | |

The firmware scales its CVs to the chip revision. The differences are said to be small.
Bob Grieb's I2/K2/L2 update (tauntek, sold with untergeek) is licensed and not ours to use or
ship. The factory RAM presets of I and K/L are on his page as SysEx in the update's format.

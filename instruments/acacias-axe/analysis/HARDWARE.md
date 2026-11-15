# AX-80 hardware: what the emulation must reproduce

Sources:
- the service manual: CPU schematic 850313A, voice schematic 850314A, block diagrams
  850321A/850322A;
- the program EPROM, revision K, disassembled with [../tools/ax80dasm](../tools/ax80dasm);
- MAME's `akaiax80.cpp`.

The manual stays outside the repository (`research/acacias-axe/`). High-resolution renders are in
`research/acacias-axe/scan/`; render them again with `pdftoppm -r 300 -f <page>`. In the large
scan, page 47 is the CPU schematic and page 45 the voice schematic. Component values are read
from that 300 dpi scan. Firmware addresses are rev K. **(open)** marks what is not settled yet.

## CPU board

| Part | Role |
|---|---|
| IC1 µPD7811G-144 | Key assigner. It scans the keyboard (two contacts per key, for velocity) and reads the wheels and pots on its A/D inputs (bend up/down/width, modulation, mod width, tune, parameter VR). It runs from the mask ROM only (PC5 high). |
| IC2 µPD7811G-144 or -119-36 | Runs the EPROM: MIDI (opto PC900), CVs, counters, display. |
| IC4 µPD2764 | Program EPROM at 0x4000-0x5FFF. |
| IC5, IC6 µPD446 | 2 KB RAM each, battery backed (CR2430). |
| IC7 74HC139, IC8 74LS138 | Address decoder: 0x1000 counters/display/panel, 0x2000 sound PPI, 0x3000 strobe, 0x4000 EPROM, 0x8000/0xC000 RAM. |
| IC9 µPD8255 "sound data" | Its A1 is wired to address line A9. |
| IC10 µPD8255, IC11 µPD8279 | Display and panel. |
| IC12 74LS373 + IC29/IC30 | Latch A1-A6 when IC9 is written. The STROBE pulse comes from a write to 0x3000. |
| IC13-15 TC4050 + resistor networks | D/A converter: IC9 port A (low byte) and port B (high byte) through buffers into an R-2R ladder (20k/10k), 16 bits. Output "VA". How linear it really is, and its scale, is **(open)**. |
| IC16-19 | Master clock: crystal X2 6.5548 MHz (later 6.5536 MHz) with a 74LS00 oscillator (IC17), 74LS293 divider (IC16). IC18/IC19 (74LS03) pick one tap per DCO group, one-hot from **IC2's own port B**: PB0-2 for DCO1, PB4-6 for DCO2 (bit 0 = /2 = 4', bit 1 = /4 = 8', bit 2 = /8 = 16'). The octave is this clock, not the divisor. |
| IC20-25 µPD8253 x 6 | 18 counters at 0x1000 + 0x10 * chip. |

### How the firmware writes a control voltage

```
mov  ($2000 + 2*channel + 0x10*mux), HL   ; 16-bit value: L -> port A, H -> port B; A1-A6 latched
mov  ($3000), A                           ; STROBE: the selected sample-and-hold follows VA
```

So the sample-and-hold address is `(address >> 1) & 0x3F`. Bits A1-A3 are the multiplexer
channel. Bits A4-A6 pick the multiplexer through a 74LS138 on the voice board, whose enable is
STROBE.

| mux (A4-A6) | IC | Channel | CV | Written at (rev K) |
|---|---|---|---|---|
| 0 | IC2 | voice 0-7 | DCO1 KB-CV (ramp slope), linear in the DCO frequency: C4 at 8' is 2090, so full scale is about 8.2 kHz | 52C0, from the counter value through the table at 0x58F9 |
| 1 | IC3 | voice 0-7 | DCO2 KB-CV | 531B |
| 2 | IC4 | 0-4 | shared: PW, resonance, DCO1 level, DCO2 level, HPF | 51CC (ch 0), 4080-40A8 (ch 1-4) |
| 3 | IC5 | voice 0-7 | VCA (envelope x velocity, with an offset of 0x0300) | 535E |
| 4 | IC6 | voice 0-7 | VCF | 533F |

Which shared CV sits on which IC4 channel follows the voice schematic's wiring (X0 PW, X1
resonance, X2 DCO1 level, X3 DCO2 level, X4 HPF). It still has to be matched against the
firmware's variables **(open)**. The ROM table assigns voice n to channel n. On the board, voices
are wired to channels in a different order, which only matters for per-voice tolerances.

The firmware refreshes the CVs in its main loop. Envelopes, LFOs, key tracking and velocity are
all computed there. They reach the voice as stepped values that droop a little between refreshes
(TL082 followers, 0.01 µF hold caps).

### Counters (DCOs)

The table at 0x5864 gives each voice its two counters (DCO1, DCO2), in order:
- IC20 counters 0, 1, 2
- IC21 counters 0, 1, 2
- ...
- IC25 counter 0

So voice 0 = IC20 counters 0/1, voice 1 = IC20 counter 2 / IC21 counter 0, ..., voice 7 = IC24
counter 2 / IC25 counter 0. The tables at 0x5877 and 0x588A hold the control words: mode 3
(square wave), 16-bit binary. Pitch is a 16-bit divisor written low byte, then high byte, and
the KB-CV follows it.

IC25 counters 1 and 2 (P1, P2) gate the clocks of the DCO1 and DCO2 groups (DCQ-1, DCQ-2 via
IC17). The firmware sets them to mode 3 at boot and never loads a count, so their outputs
stay high and the clocks pass. What they were meant for is **(open)**; it does not matter for
the sound.

Each voice returns a **GATE** line to its DCO2 counter's gate input. In mode 3, a rising gate
reloads the counter. So hard sync restarts DCO2's counter at DCO1's edge, not only its ramp.

## Firmware behaviour (rev K, seen in the phase 2 trace)

Measured by running the firmware in `core/` (14.11.2026); `tools/ax80_trace` reproduces it.

- **MIDI in.**
  - The serial interrupt (mask ROM 0x0028 → 0x4028) runs 0x491E, which puts RXB into a
    64-byte ring at 0xC46F; 0xF1 marks an empty slot.
  - The main loop's parser at 0x4936 dispatches on the status nibble (table at 0x4974).
  - Note on is 0x54CF, note off is 0x569C. The receive channel is at 0xFF26 (0 = channel 1).
- **UART.** The firmware sets 8 data bits and *two* stop bits (SML 0xCF, ×64, clock from the
  timer flip-flop). MAME's receiver samples once per bit time, not 64 times, and takes a byte
  as one start sample plus eleven more. A time-based model of the line lost about one byte in
  five, depending on the clock phase. The core therefore feeds the receiver sample by sample
  (`rxd()` in core/ax80_core.cpp): 12 samples per byte, 384 µs, exact at every phase. A note
  on now arrives at every one of 120 tested phases.
- **Programs.** 0x4AE5 copies program `VV:00` (45 bytes) into the edit buffer at 0xC342.
  - Programs 0x00-0x1F are the 32 factory presets in the EPROM at 0x5A60.
  - Programs 0x20-0x5F are the 64 user programs in battery RAM at 0xB800-0xC33F, which is IC5
    and then IC6.
  - 0x4B19 then applies the 45 parameters one by one, through the table at 0x4B3B.
- **Panel (8279 keys, IC2's A/D).** Found by pressing keys in the core (phase 4):
  - 0x40D7 polls the 8279 about 140 times a second: status 0x1061 (bits 0-2 = FIFO count),
    then data 0x1060 & 0x3F. Codes 0x00-0x1F are the 32 number keys, 0x20-0x2F the function
    keys (table at 0x40F9). 0x2E is EDIT: it sets VV:09 bit 3 and VV:02 = 0. Others seen:
    0x28 VV:09 = 0x04, 0x29 VV:09 = 0x11, 0x2A VV:09 = 0x02, 0x2F VV:09 = 0x41; 0x22, 0x23,
    0x24, 0x2D toggle bits of VV:0A; 0x26/0x27 change VV:01. Not yet matched to the panel's
    names (owner's photo: MIDI, KEY TRANS, M.WHEEL OSC/VCF, TAPE, WRITE, CHORD MEMORY, HOLD,
    A, B, PRESET, EDIT, DOWN/UP), except: 0x22 is M.WHEEL OSC (0x448D: XRI VV:0A bit 7,
    clears VV:3F, VV:2F, VV:4C), 0x24 M.WHEEL VCF (0x44CC: bit 6, clears VV:4D); both are
    ignored in tape mode (VV:09 bit 4) and off after power-on. The table at 0x40FB holds one
    handler per code 0x20-0x2F (index = code - 0x20).
  - IC2's A/D, two groups scanned in turn: AN0 bend up (VV:39), AN1 bend down (VV:3B), AN2
    PITCH BEND, the range (VV:3D; / 0x15 gives VV:52, 0-12 semitones), AN3 the mod lever, read
    inverted (VV:3F); AN5 MODULATION, the depth (VV:43), AN6 PARA (VV:45), AN7 TUNE (VV:47).
    0x4789: min(255, VV:3F + VV:2F) * VV:43 / 256 goes to VV:4C (added to the DCOs' LFO depth at
    0x5050) if VV:0A bit 7 is set, to VV:4D (the VCF's, 0x50A0) if bit 6 is. VV:2F is MIDI's
    mod wheel, CC1 * 2 (0x4A18).
  - In edit mode a number key selects parameter VV:02 = table 0xC509[key] (0x4167). The
    table is the identity except where LFO SELECT (24) and EG SELECT (30) remap it: keys
    20-23 edit LFO OSC-1 (20-23), OSC-2 (33-36) or VCF (37-40); keys 25-29 edit EG-1 (25-29)
    or, with EG SELECT = VCF, EG-2 (41-45).
  - The PARA pot is AN6 (read as CR2). 0x47EE reads it every fifth call, 14 times a second
    (VV:49 counts); 0x4853 takes it only if it moved by 2 or more since the last reading
    (VV:45). Then 0x47FC, in edit mode, stores clamp((AN6 >> 1) - 14, 0, 99) / step into
    0xC342 + VV:02 and calls 0x4B19. The step per parameter is the table at 0x4826 (40 for
    the 3-way switches, 30 for 4-way, 50 for on/off, 2 for OSC-2 FREQ RANGE, else 1).
  - A program load (0x4AE5) ends edit mode (VV:09 &= 0x77). A power-on loads program 00;
    the edit buffer in battery RAM is not kept.
- **SysEx.** The F0 handler at 0x4ABB jumps to 0x5D01 only if the byte at 0x5D00 is 0xFF. In
  the stock I, K and L EPROMs that byte is preset data (0x63), so stock firmware ignores SysEx.
  The RAM preset `.syx` files need the I2/K2/L2 update. Patches therefore come from the factory
  ROM, or from a battery-RAM image.
- **Waveform switches.** IC9 port C is written at 0x4BD4 when a program is loaded, and not
  while notes play. The parameter handlers give the bits:
  - DCO1 waveform (0x4BC3): value 0-3, port bits 2/3 = (value << 2) XOR 0x04. That reads
    as off / A / B / A+B if bit 2 is active low. The JFET saw switch is plausibly the
    active-low one, so the model takes bit 2 low = saw on and bit 3 = pulse on.
  - DCO2 waveform (0x4C15): the same on bits 4/5.
  - Sub (0x4BE5): bit 6 is set when the value is 0, so bit 6 high = sub off.
  - Sync (0x4C27, table at 0x4C3D): value 0 gives 0, value 1 gives bits 0+1, value 2 gives
    bit 0 only. So bit 0 = sync on, and bit 1 tells the two kinds apart. Which kind is HARD
    is **(open)**; the model treats both as hard sync for now.
  - Factory presets use 0x00-0x7C; every value fits this reading.
- **Octave.** The DCO1 divisor for C4 is 6286 in every factory preset; the octave is the
  clock select on IC2 port B (see IC16-19), written at 0x4BB1 (DCO1, table 0x4BB7) and 0x4E45
  (DCO2). The DCO2 divisor carries its interval and detune.
- **Shared CVs (mux 2).** Ranges over the 32 factory presets fit the schematic order:
  - ch 0 = PW: 0 = square, up to 57343 (narrow), moved by LFO and envelope;
  - ch 1 = resonance, ch 2 = DCO1 level (mostly 65535), ch 3 = DCO2 level;
  - ch 4 = HPF: 0 in most presets, 65535 in preset 04.
- **Program format.** 45 bytes, byte i = panel parameter i+1 in the service manual's
  numbering (1 FREQ RANGE, 2 WAVE, 3 PW, 4 PWM, 5 SUBOSC, 6 OSC-1 LEVEL, 13 OSC-2 LEVEL,
  14 CUT OFF FREQ, 15 RESONANCE, 16 EG DEPTH, 17 KEY FOLLOW, 18 KEY VELOCITY, 19 HPF,
  20 LFO, 24 LFO SELECT, 25-28 ADSR, 29 KEY FOLLOW, 31 KEY VELOCITY, 32 LEVEL; the rest not
  named yet). Values 0-99. The handler table at 0x4B3B is in the same order. Level,
  resonance and HPF reach their CVs linearly (value / 99 x 65535).
  `tools/make_patch_nvram.py` writes a changed preset as user program 0x20.
- **VCF tracking.** With the keys at C3/C4/C5 the VCF word rises by 6120 per octave at KEY
  FOLLOW 99 (presets 0x15, 0x16) and in proportion below (58 gives 3576). Taken as 100 %
  tracking, the full word spans 10.7 octaves.
- **VCF scale, absolute.** The service manual's resonance adjustment (7-4) sets, on P1, OSC
  levels 0, cutoff 50, resonance 99, EG depth 50, sustain 99, key follow 0. Each voice is then
  trimmed to oscillate at 233 Hz (A#3). The firmware sends VCF word 32896 and RES word 65535
  for it. So the cutoff is 5.6 Hz x 2^(10.71 x word / 65535): 5.6 Hz to about 9.4 kHz.
  The model, given that patch, oscillates at 233.0 Hz.
- **Sawtooth level.** Adjustment 7-2 trims the ramps to 10 Vpp (IC101 pin 1); 7-3 trims each
  DCO1 ramp so that PW 0 gives a 50 % square, so the PW threshold at 0 is half the ramp.

### Against the publicsamples recordings (14.11.2026)

41 user patches of a real unit, 44.1 kHz; their patch data is unknown.
- **Tuning:** within ±1.5 cent over three octaves (the unit was tuned with TUNE). The
  model's C4 was 260.7 Hz (-6 cent) with its TUNE pot at 0x70 (2.2 V). TUNE (IC2 AN7) is
  read all the time and moves every DCO divisor: 0x00 -50.0 cent, 0x80 -0.1, 0xFF +49.2,
  in steps of 0.4 to 0.9 cent; the plugin's TUNE 0 is 0x80.
- **Sawtooth:** rising ramp, sharp drop, as modelled. The resonance rings after each drop.
- **Square tops** droop as through a 40-60 Hz first-order high-pass (Wobble Square); the
  model gives 19 Hz with the HPF at 0. The patch's own HPF setting is unknown, so this is
  not yet a correction.
- **Refresh.**
  - The per-voice CVs (mux 0, 1, 3, 4) are refreshed about every 15 ms (66 Hz).
  - The shared CVs (mux 2) are refreshed about every 7.5 ms (132 Hz).
  - The DCO1 divisors are rewritten every 15 ms while an LFO moves them.
- **LFO (factory preset 6, program 05).**
  - Vibrato at about 6.6 Hz, ±0.7 % on the DCO1 divisor (6241-6332 around 6286 for C4).
  - The DCO1 KB-CV moves in step with it, on every voice, held or not.
  - The PW CV (mux 2 ch 0) sweeps slowly.
- **Note on.**
  - The voice's counter is loaded with 2 for about 0.6 ms, then with its divisor. This
    probably restarts the phase.
  - DCO2 got 4182 against DCO1's 6286 for this patch, a fifth up.
  - The VCA and VCF CVs rise and fall with the envelopes and release after note off.

## Tape (rev K; the same addresses in I and L)

Found in the firmware (14.11.2026); `tools/ax80_tape` runs these routines offline, and the
plugin's TAPE menu runs them on a second unit.

- **Hardware.** Two bits of IC2's port C (MC = 0x7F, PC7 the only output): PC2 is TAPE
  INPUT (through a comparator), PC7 TAPE OUTPUT. Port C's other inputs: PC4 the foot switch
  (VV:17), PC6 sustain.
- **Keys.** TAPE is 8279 code 0x29 (0x456C). It toggles VV:09 bit 4 and is ignored in edit
  mode (VV:09 bit 3). Entering tape mode clears VV:1D (the file number). In tape mode the
  number keys 30/31/32 (codes 0x1D/0x1E/0x1F) pick SAVE/VERIFY/LOAD (VV:1C = 0x10/0x20/0x30);
  a number key below them sets the file number VV:1D = key + 1 (1-29); the same function key
  again starts it (dispatch 0x4224). TAPE again leaves tape mode (0x4591): 0x42AE, then the
  program is loaded again (0x4AE5), so edits are lost.
- **Format.** A timer interrupt (0x489D, while VV:1C bit 0 is set) puts bit 7 of entry
  VV:1B of a 64-entry table at 0xC731 onto PC7, one entry per tick (TM0 = 8 while saving,
  about 260 µs). A byte (0x443E) is a start bit, 8 data bits LSB first, 2 stop bits, 4 table
  entries each: a 0 bit (and the start bit) is FF FF 00 00, one long cycle; a 1 bit is
  FF 00 FF 00, two short cycles. The table's last 20 entries stay as the leader left them
  (more short cycles). Half-periods are about 260 µs (short) and 510 µs (long).
- **Handshake.** VV:1C bit 1 = table free (the ISR sets it on reaching entry 0x40, then idles
  between entries 0x3E and 0x3F), bit 2 = table ready (the writer sets it; the ISR then
  starts at entry 0 and clears bits 1 and 2).
- **Save (0x4262).** VV:1C |= 1, TM0 = 8; leader (0x4423: the table alternating, about 10 s);
  0xAA; the file number VV:1D; 0xB800..0xC340 (2881 bytes) with their sum; the sum; 30 x 0x55.
  Then "End" (0x4299) and 0x42AE: TM0 = 0x0C, VV:1C = VV:1D = 0, EI. 59.5 s in all.
- **Load (0x42C0).** DI; sync (0x43E9: 0x20 short half-periods in a row; 0x43DA counts loop
  passes until PC2 changes); a byte (0x439B) must be 0xAA, the next < 0x1E is the file
  number. With VV:1D set and another number on tape, 0x4319 shows "PAS." and searches on.
  Then 0xB800..0xC341 (2882 bytes, with the sum) straight into the battery RAM; the sum
  checked: "End", or "Err-" (0x43F8). A failed load leaves what it read so far.
- **Verify (0x432E).** As load, but compares with 0xB800..0xC340: "good" (0x437F) or "Err-".
- **Display.** VV:04..VV:07, segments gfedcba from left to right (0x77 A, 0x79 E, 0x54 n,
  0x5E d, 0x6F g/9, 0x5C o, 0x50 r, 0x73 P, 0x6D S/5; bit 7 the dot).
- **The writer's race.** The byte writer ends with ANIW VV:1C,$FD / ORIW VV:1C,$04 / RET. A
  timer tick between the two, while the ISR idles, sets bit 1 again: the next byte then
  overwrites the table before it was played. With the emulation's cycle timing this happens
  at the first byte (0xAA) of every save, at every start phase tried: the tape loses its
  sync byte and loads nowhere. A tape from a real unit (Jexus's) has it, so the real timing
  avoids the window. The core watches the RET (found by its bytes, the same in I, K and L):
  if both bits are set and the ISR idles, it does what the ISR does one tick later (start
  the table). All later bytes never meet the race.

## Voice board (voice 1; voices 2-8 are the same, IC2nn-IC8nn)

Per voice inputs: DCO-1, DCO-2 (counter squares), DCO-1 KB-CV, DCO-2 KB-CV, VCF, VCA. Output:
GATE. Shared lines: HARD SYNC, SOFT SYNC, DCO1 saw on, DCO1 pulse on, DCO2 saw on, DCO2 pulse
on, SUB on (IC9 port C, level-shifted to ±15 V by IC7 for the JFET switches), PW, DCO1 level,
DCO2 level, resonance.

1. **Ramp generators.** IC102 2/2 (DCO1) and IC101 2/2 (DCO2), NJM4558 integrators:
   - The integrator capacitor is 0.001 µF (C104 for DCO2, C105 for DCO1).
   - The charging current comes from the KB-CV through 62k (R104, R106).
   - A PNP 2SA608 (TR101, TR102) discharges the capacitor. It is triggered through a small
     differentiator from the counter edge: C106 0.0022 µF / C108 0.001 µF, DS448 diodes.
   - DCO1's level is trimmed by VR102 47k ("sawtooth level", with R105 10k). DCO2's level is
     trimmed on the shared VA buffer.
2. **Slice.** IC102 1/2 (DCO1, threshold = PW) and IC101 1/2 (DCO2, fixed) turn the ramps into
   pulses (R120 10k, R16/R117 5.1k, R122 100k, R123 51k).
3. **Gating.** CD4011 IC104 switches the pulses on and off. JFETs 2SK30A (TR103, TR104,
   R121 1M, R134/R136 240k) switch the saws.
4. **Sync.** IC103 (CD4011) combines DCO1 with HARD/SOFT. Its output is GATE, back to the
   counter (R101 100k, R111 10k, D103).
5. **Sub oscillator.** CD4013 IC105: divides DCO1's pulse by two (square, one octave down).
6. **Mixing into the CEM3372** (IC106):
   - input A (pin 6) = DCO1 saw + pulse + sub;
   - input B (pin 7) = DCO2 saw + pulse;
   - mixing resistors R131/R132 15k, R135 47k, R130 330k, coupling 10 µF;
   - level CVs on pins 5 and 8.
7. **CEM3372 filter.**
   - Capacitors C114, C115, C116 0.033 µF and C113 330 pF: ratio 100, as the datasheet says.
   - Cutoff CV on pin 15: the VCF CV through 33k (R142, R143) with R144 30k, R145/R146 22k.
   - Resonance CV on pin 10, through a network with VR101 100k "RESONANCE" (trim), R139
     300k, R149 560k, R128 15k, R141 1k, and diodes GMA-01 D108/D109. The diodes probably limit
     the resonance **(open)**.
   - VCA CV on pin 13.
8. **Output.** Pin 14 drives IC107 1/2 (NJM4558) as a current-to-voltage converter: R148 47k,
   C121 22 pF.

## Output stage (shared)

1. The 8 voices are summed through 10k each (R16 per voice) into IC27 1/2 (TL082, 10k / 22 pF).
2. The **high-pass** is BA6110 IC28, an OTA:
   - Its series capacitor is C38 0.0033 µF, with R23/R24 1k and R25 100k.
   - Its bias current comes from the HPF CV through PNP TR1 (2SA608, R20 24k, R21 620k,
     C47 10 µF, so the CV is smoothed).
3. Then the IC27 2/2 buffer, 10 µF and 220 Ω to the mono output.

## ROM revisions

| EPROM | CEM3372 | Note |
|---|---|---|
| I | B | lot 8425/8427 (manual) |
| K | C | MAME's default; analysed here |
| L | D | |

The firmware scales its CVs to the chip revision; the differences are said to be small. Bob
Grieb's I2/K2/L2 update (tauntek, sold through untergeek) is licensed, so it is not ours to use or
ship. The factory RAM presets of I and K/L are on his page as SysEx, in the update's format.
The mask ROM (4 KB) is the same in both CPUs. Its vectors jump into the EPROM at 0x4008, 0x4010, ...

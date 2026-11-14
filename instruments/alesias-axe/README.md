# Alesia's Axe

Planned emulation of the Akai AX-80 (1984, 8 voices) as a plugin. Part of
[LOGAN Interplanetary](../../README.md). Until 14.11.2026 the research ran as "Logans AX".

Status: research only, no code yet. The research (service manual, schematics, links, notes) is
kept outside the repository in `research/alesias-axe/` of the umbrella folder;
`HIER_STARTEN.md` there is the starting point.

## What is known so far

- The voice is analog: one CEM3372 per voice (mixer, 4-pole low-pass, VCA), sawtooth shaping
  with NJM4558, sub-oscillator from flip-flops, shared high-pass/output stage (BA6110).
- Pitch comes from digital counters (µPD8253), controlled by two µPD7811 processors. This part is
  digital, which makes the AX-80 a hybrid: firmware plus analog voices.
- MAME has an incomplete AX-80 driver (no sound) and models of the µPD7811, 8253, 8255, 8279 and
  the CEM3372. Ostrich 220 in the sibling project already builds on our MAME fork.

## Open decisions

- Framework: DPF (like the Ostrich instruments) is the favourite.
- Run the AX-80's firmware (like Ostrich) or model the control logic directly.

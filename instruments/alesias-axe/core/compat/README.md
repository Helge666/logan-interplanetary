<!-- SPDX-License-Identifier: BSD-3-Clause -->
# compat

A minimal stand-in for MAME's `emu.h`, so that MAME device sources (here the µPD7810 core)
compile without the MAME framework. Copied from Ostrich 220 (`Helge666/ostrich-not-emu`,
`plugin/compat/`, commit 63f08744) and extended for the AX-80:

- `PAIR` and `COMBINE_DATA`;
- `devcb_read_line`, `devcb_read8` defaults and arrays;
- `memory_view`, used for the µPD7811's internal RAM;
- edge-triggered inputs and a PC hook for tracing.

The licence and copyright lines in each file are kept as they were.

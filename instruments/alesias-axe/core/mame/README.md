<!-- SPDX-License-Identifier: BSD-3-Clause -->
# mame

The few MAME sources AX80Core is built from, copied unchanged from MAME (via the fork
`Helge666/mame`, commit 0c6183f8, MAME as of October 2026) so that the repository builds
without a MAME checkout. Every file here is under the BSD-3-Clause licence, as its first
line says; `LICENSE` is MAME's copy of that licence text (`docs/legal/BSD-3-Clause`), the
copyright holders are named at the top of each file.

| File | What |
|---|---|
| `src/devices/cpu/upd7810/*` | the µPD7810/7811 CPU core and disassembler |
| `src/lib/util/strformat.*`, `disasmintf.*` | what the core and the disassembler include |
| `src/osd/osdcomm.h` | basic types |

The paths are MAME's, so `tools/build_core.sh` can point at a full MAME tree instead
(`MAME=<path>`). The stand-in for the rest of MAME is `../compat/`.

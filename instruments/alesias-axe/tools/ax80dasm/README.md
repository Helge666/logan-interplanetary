# ax80dasm

Disassembles a µPD7811 image (the AX-80's mask ROM or program EPROM) with MAME's µPD7810
disassembler, without the rest of MAME. `emu.h` here is a minimal stand-in for MAME's.

Build (on the build host, against the MAME sources of the Ostrich checkout):

```bash
M=/data/coding/Ostrich-not-Emu/ostrich-not-emu/third_party/mame
nice -n 19 g++ -std=c++20 -O1 -I. -I$M/src/osd -I$M/src/lib/util -I$M/src/devices/cpu/upd7810 main.cpp $M/src/devices/cpu/upd7810/upd7810_dasm.cpp $M/src/lib/util/disasmintf.cpp $M/src/lib/util/strformat.cpp -o ax80dasm
```

Use: `ax80dasm ax-80k.ic4 4000 > k.asm` (EPROM at 0x4000), `ax80dasm mask.bin 0000` (mask ROM).
The images and listings stay outside the repository
(`/data/coding/Logan-Interplanetary/work/alesias-axe/dasm/`).

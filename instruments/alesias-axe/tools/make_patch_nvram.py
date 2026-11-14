# SPDX-License-Identifier: BSD-3-Clause
"""Build a battery-RAM image (4 KB) whose user program 0x20 is a factory preset with some
parameters changed, for ax80_trace / ax80_render.

    python3 make_patch_nvram.py <program.ic4> <out.nv> [--base N] [param=value ...]
    python3 make_patch_nvram.py ax-80k.ic4 res233.nv --cal-7-4

A program is 45 bytes, byte i = panel parameter i+1 (service manual numbering: 1 FREQ RANGE,
2 WAVE, 3 PW, ..., 14 CUT OFF FREQ, 15 RESONANCE, ..., 32 LEVEL).  Factory presets sit in the
EPROM at 0x5A60 (file offset 0x1A60); user programs 0x20-0x5F at 0xB800 + 45 n, which is the
start of the RAM image.  Select the result with program change 0x20.

--cal-7-4 is the service manual's resonance adjustment (7-4): on preset P1, OSC levels 0,
cutoff 50, resonance 99, EG depth 50, key follow / velocity / HPF 0, ADSR 0/0/99/0, level 99.
The filter then oscillates at 233 Hz (A#3).
"""
import sys

CAL_7_4 = {6: 0, 13: 0, 14: 50, 15: 99, 16: 50, 17: 0, 18: 0, 19: 0,
           25: 0, 26: 0, 27: 99, 28: 0, 29: 0, 31: 0, 32: 99}


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    rom = open(argv[1], 'rb').read()
    out = argv[2]
    base, changes = 0, {}
    args = argv[3:]
    while args:
        a = args.pop(0)
        if a == '--base':
            base = int(args.pop(0), 0)
        elif a == '--cal-7-4':
            changes.update(CAL_7_4)
        else:
            k, v = a.split('=')
            changes[int(k)] = int(v, 0)
    prog = bytearray(rom[0x1A60 + 45 * base:0x1A60 + 45 * (base + 1)])
    for param, value in changes.items():
        if not 1 <= param <= 45 or not 0 <= value <= 99:
            raise SystemExit('parameter %d = %d out of range' % (param, value))
        prog[param - 1] = value
    nv = bytearray(4096)
    nv[0:45] = prog
    open(out, 'wb').write(nv)
    print(' '.join('%02x' % b for b in prog))
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))

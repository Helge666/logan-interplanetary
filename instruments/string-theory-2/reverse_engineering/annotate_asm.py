"""Replace [ebp+0x....] operands in an objdump listing with SynthMaker variable names.

Usage: objdump -D -b binary -m i386 -M intel X.bin | python3 -I annotate_asm.py X.json
"""
import json
import re
import sys

meta = json.load(open(sys.argv[1]))
names = {}
for v in meta["vars"]:
    width = 16 if v["kind"] != "array" else 16 * v["size"]
    names[v["data_off"]] = (v["name"], width)


def sub(m):
    reg, off = m.group(1), int(m.group(2), 16)
    for base, (name, width) in names.items():
        if base <= off < base + width:
            lane = (off - base) // 4
            idx = f"[{lane // 4}]" if width > 16 else ""
            return f"{name}{idx}.{lane % 4}" if reg is None else f"{name}{idx}[{reg}].{lane % 4}"
    return m.group(0)


print("; ins:", meta["ins"], "outs:", meta["outs"])
for v in meta["vars"]:
    print(f"; {v['kind']:5} {v['name']:<20} init={v.get('init')} size={v.get('size')}")
for line in sys.stdin:
    line = re.sub(r"\[ebp\+(?:(eax)\*1\+)?0x([0-9a-f]+)\]", sub, line.rstrip("\n"))
    print(re.sub(r"^\s*[0-9a-f]+:\s+(?:[0-9a-f]{2} )+\s*", "    ", line))

"""Export every compiled DSP code block of a parsed .osm schematic.

For each CInstCodeEdit, writes into <out_dir>:
  <n>_<path>.bin   machine code (section 1 of the first compiled object)
  <n>_<path>.json  pins, variables (name, kind, init, data offset) and module path

Disassemble with e.g.:  objdump -D -b binary -m i386 -M intel <file>.bin
Variables are addressed as [ebp+data_off]; see annotate_asm.py.

Usage: python -I export_code.py schematic.osm <out_dir>
"""
import json
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import osm_parse as P  # noqa: E402


def walk(c, path, out):
    if c is None:
        return
    if c["class"] == "CInstCodeEdit":
        out.append((path, c))
    for k in c.get("children", []):
        name = k.get("caption") if k else None
        walk(k, f"{path}/{name}" if k and k["class"] == "CInstCustom" else path, out)


def main():
    data = Path(sys.argv[1]).read_bytes()
    out_dir = Path(sys.argv[2])
    out_dir.mkdir(exist_ok=True)
    top = P.parse_component(P.Reader(data, 0x102E91), 0)
    blocks = []
    walk(top, top.get("caption", ""), blocks)
    for n, (path, c) in enumerate(blocks):
        o = c["compiled"]
        stem = f"{n:02d}_" + re.sub(r"[^A-Za-z0-9]+", "_", path).strip("_")
        (out_dir / f"{stem}.bin").write_bytes(o["sections"][1])
        meta = {
            "path": path,
            "offset": c["offset"],
            "ins": [n for _, n in o["ins"]],
            "outs": [n for _, n in o["outs"]],
            "vars": [{k: v[k] for k in ("kind", "name", "init", "size", "data_off") if k in v}
                     for v in o["vars"]],
        }
        (out_dir / f"{stem}.json").write_text(json.dumps(meta, indent=1))
        print(stem, len(o["sections"][1]), "bytes")


if __name__ == "__main__":
    main()

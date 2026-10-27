"""Parser for SynthMaker .osm schematics (binary CArchive format, as embedded in exported plugins).

Structure was reverse engineered from StringConcerto_II.dll (FL SynthMaker export, 2011):
  - schematic loader          FUN_10121e50  (component list + link list)
  - component base Serialize  FUN_10126bc0  (u8, u8, caption, then type-specific vtable+0x5c)
  - module (CInstCustom)      FUN_10110780
  - link                      FUN_10164630  (CLink::LoadBin)
  - type id -> class          FUN_1014ffb0  (see typemap.tsv)

Usage: python -I osm_parse.py schematic.osm [start_offset_hex]
"""
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
VERSION = 0x16C  # file format version, assumed from header; all "newer than" branches taken


def load_typemap():
    m = {}
    p = HERE / "typemap.tsv"
    if p.exists():
        for line in p.read_text().splitlines():
            i, cls, ser, load = line.split("\t")
            m[int(i)] = (cls, ser, load)
    return m


TYPEMAP = load_typemap()
EMPTY_LOADER = "101d6670"
BASE_SERIALIZE = ("10126bc0", "10191840")  # 10191840 is a thunk to 10126bc0


class ParseError(Exception):
    pass


class Reader:
    def __init__(self, data, pos=0):
        self.d = data
        self.p = pos

    def u8(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def u16(self):
        v = struct.unpack_from("<H", self.d, self.p)[0]
        self.p += 2
        return v

    def i16(self):
        v = struct.unpack_from("<h", self.d, self.p)[0]
        self.p += 2
        return v

    def u32(self):
        v = struct.unpack_from("<I", self.d, self.p)[0]
        self.p += 4
        return v

    def i32(self):
        v = struct.unpack_from("<i", self.d, self.p)[0]
        self.p += 4
        return v

    def f32(self):
        v = struct.unpack_from("<f", self.d, self.p)[0]
        self.p += 4
        return v

    def f64(self):
        v = struct.unpack_from("<d", self.d, self.p)[0]
        self.p += 8
        return v

    def raw(self, n):
        v = self.d[self.p:self.p + n]
        if len(v) != n:
            raise ParseError("read past end")
        self.p += n
        return v

    def count(self):
        """MFC CArchive::ReadCount / string length prefix."""
        n = self.u8()
        if n < 0xFF:
            return n
        n = self.u16()
        if n == 0xFFFE:  # unicode marker, not expected here
            raise ParseError("unicode CString")
        if n < 0xFFFF:
            return n
        return self.u32()

    def cstr(self):
        return self.raw(self.count()).decode("latin-1")

    def peek(self, n=32):
        return self.d[self.p:self.p + n].hex(" ")


# ---- type-specific loaders (vtable slot 23, +0x5c) -------------------------------------------
# Each takes (reader, component dict). Filled in per class as they are reverse engineered.

def ld_allin(r, c):
    if c["type"] == 0x8A:
        c["kind"] = r.u8()
        c["flag"] = r.u8()
        c["label"] = r.cstr()


def ld_allout(r, c):
    if c["type"] == 0x8B:
        c["kind"] = r.u32()
        c["flag"] = r.u8()


def ld_gui_area(r, c):
    """FUN_10165e30: GUI area (front panel geometry)."""
    c["area"] = [r.i32() for _ in range(4)]
    fl = r.u8()
    c["area_flags"] = fl
    if (fl & 0xF) != 0xF:
        c["area_f"] = [r.f32() for _ in range(4)]
    c["area_b"] = r.u8()


def ld_pin_geometry(r, c):
    """FUN_10232340: custom pin layout of a resized primitive."""
    c["pin_rects"] = [struct.unpack_from("<IIIIII", r.raw(24)) for _ in range(r.u32())]
    c["pin_ids"] = [r.u16() for _ in range(r.u32())]


def ld_edit_base(r, c):
    """FUN_10232b20: base of edit/knob-like primitives."""
    c["eb_w"] = r.u32()
    c["eb_flag"] = r.u8()
    if r.u8():
        ld_pin_geometry(r, c)


def ld_button(r, c):
    """FUN_10226910 -> FUN_102341c0"""
    c["flag"] = r.u8()
    if r.u8():
        ld_pin_geometry(r, c)


def ld_edit_float(r, c):
    ld_edit_base(r, c)
    c["value"] = r.f32()


def ld_wireless_in(r, c):
    """FUN_1016b480"""
    c["kind"] = r.u8()
    c["flag"] = r.u8()
    c["w48"] = r.u16()


def ld_bitmap_file(r, c):
    """FUN_10211070: either index into the file's image table or inline image bytes."""
    if r.u8():
        c["image_index"] = r.i32()
    else:
        c["image"] = r.raw(r.u32())


def ld_wireless_out(r, c):
    """FUN_10149c30 (+ FUN_10149400): wireless output with list of link groups."""
    c["kind"] = r.u32()
    c["flag"] = r.u8()
    c["groups"] = [[r.i32() for _ in range(r.u32())] for _ in range(r.u32())]


def ld_edit_int(r, c):
    ld_edit_base(r, c)
    c["value"] = r.i32()


def ld_edit_string(r, c):
    ld_edit_base(r, c)
    c["value"] = r.cstr()


def read_var(r, kind):
    """CVarFloat / CVarFloatArray / CVarInt (FUN_102e3c60 / 102e54f0 / 102e4950)."""
    v = {"kind": {1: "float", 2: "array", 3: "int"}[kind], "name": r.cstr()}
    if kind == 1:
        v["init"] = r.f32()
    elif kind == 3:
        v["init"] = r.i32()
    else:
        v["size"] = r.u32()
    v["data_off"] = r.u32()
    n = r.u16()
    v["refs"] = [(r.u32(), r.u8(), r.u8()) for _ in range(n)]
    if kind == 2:
        ik = r.u8()
        v["init_kind"] = ik
        if ik == 1:
            v["init"] = r.f32()
        elif ik == 2:
            v["init"] = (r.f32(), r.f32())
    return v


def read_code_object(r):
    """FUN_1024dd20: compiled DSP code (pins, variables, machine-code sections, relocations)."""
    o = {}
    o["ins"] = [(r.u8(), r.cstr()) for _ in range(r.u8())]
    o["outs"] = [(r.u8(), r.cstr()) for _ in range(r.u8())]
    nv = r.u16()
    o["vars"] = [read_var(r, r.u8()) for _ in range(nv)]
    o["sections"] = [r.raw(r.u32()) for _ in range(4)]
    o["globals_a"] = [(r.u32(), r.u8()) for _ in range(r.u8())]
    o["globals_b"] = [(r.u32(), r.u8()) for _ in range(r.u8())]
    return o


def ld_code(r, c):
    """FUN_101fb3f0: CInstCodeEdit (SynthMaker 'Code' component)."""
    if r.u8():
        c["compiled"] = read_code_object(r)
    # source text is not stored in exported (player) schematics
    c["grid_w"] = r.f32()
    c["grid_h"] = r.f32()
    c["n_in"] = r.u8()
    c["n_out"] = r.u8()
    c["c_str"] = r.cstr()
    c["c_flag"] = r.u8()
    if r.u8():
        c["compiled2"] = read_code_object(r)


def ld_cstr_field(r, c):
    c["text"] = r.cstr()


def ld_edit_bool(r, c):
    ld_edit_base(r, c)
    c["value"] = bool(r.u8())


def ld_index_selector(r, c):
    """FUN_101b2ee0"""
    ld_midi_base(r, c)
    c["flag"] = r.u8()
    if r.u8():
        ld_pin_geometry(r, c)


def ld_midi_base(r, c, single=True):
    """FUN_10134d50: size + selection (single index, or list when the object's +0x75 flag is 0)."""
    c["size"] = (r.f32(), r.f32())
    if single:
        c["sel"] = r.u32()
    else:
        c["sel"] = [r.u32() for _ in range(r.u32())]


def ld_int_list(r, c):
    """FUN_101c7d00 / FUN_101f0220: u32 count + u32 values"""
    c["values"] = [r.i32() for _ in range(r.u32())]


def ld_string_array(r, c):
    """FUN_101c72a0"""
    c["values"] = [r.cstr() for _ in range(r.u32())]


def ld_multiline_edit(r, c):
    """FUN_101dd380"""
    c["w"] = r.u32()
    c["h"] = r.u32()
    c["text"] = r.cstr()


def ld_colour_dialog(r, c):
    c["rgb"] = r.raw(3).hex()


def ld_wave_file(r, c):
    """FUN_101f6e30: u32 n, n pairs of u32"""
    c["pairs"] = [(r.u32(), r.u32()) for _ in range(r.u32())]


# loaders that read only fixed-size fields: struct format (little endian)
FIXED = {
    "CInstMultiplexer": "II",  # FUN_101ff280: n inputs, data type
    "CInstLSwitchInt": "B", "CInstLSwitchFloat": "B", "CInstLSwitchString": "B",  # FUN_1017cd50
    "CInstLSwitchGraph": "B", "CInstLSwitchIntArray": "B", "CInstLSwitchStringArray": "B",
    "CInstLSwitchColour": "B",  # FUN_101b5550
    "CInstSFZ": "I", "CInstMidiToMultiVoice": "I",  # FUN_1014a9d0 (ver>0x6e: skip 4)
    "CInstFPController": "I",  # FUN_1018ee40
    "CInstFloatRand": "I",  # FUN_101a2fb0
    "CInstFloatGetAt": "I", "CInstIntGetAt": "I",  # FUN_101c3500 / FUN_101c74b0
    "CInstCounter": "I",  # FUN_101c8a30
    "CInstBSelInt": "B",  # FUN_101ca9e0
    "CInstBoolToTriggerUp": "B", "CInstBoolToTriggerDown": "B",  # FUN_101e7f00
    "CInstGuiDropList": "I",  # FUN_101da9c0
    "CInstTSwitchFloat": "I", "CInstTSwitchInt": "I",  # FUN_10212930 / FUN_10213c70
    "CInstMouseDragAcuX": "I", "CInstMouseDragAcuY": "I",  # FUN_1020f650
    "CInstMouseDragAcuXY": "II",  # FUN_1020e300
    "CInstDispFFT": "II", "CInstDispFFTLog2": "II", "CInstDispWave": "II",  # FUN_10238e30
    "CInstBSelString": "B", "CInstBSelFloat": "B",  # FUN_102136f0
    "CInstBusGroup": "BI", "CInstBusEnd": "BI",  # FUN_10208da0 / FUN_101e4870 (n pins, float)
    "CInstNSelIn": "II", "CInstNSelInSmooth": "II",  # FUN_102073a0 / FUN_101ad710
    "CInstCounterUpDown": "IBIIII",  # FUN_101d4c60
}


def ld_float_array(r, c):
    """FUN_102164e0"""
    c["values"] = [r.f32() for _ in range(r.u32())]


def ld_bitmap_inline(r, c):
    """FUN_101cd310"""
    if r.u8():
        c["image"] = r.raw(r.u32())


def ld_preset(r, c):
    """FUN_101ef010: CInstPreset ('Preset Parameter'): value for every preset slot."""
    c["preset_values"] = [r.f32() for _ in range(r.u32())]
    c["flag"] = r.u8()
    c["value"] = r.f32()
    c["p4c"] = r.u32()
    c["flag2"] = r.u8()


def ld_preset_string(r, c):
    """FUN_101914d0"""
    c["preset_values"] = [r.cstr() for _ in range(r.u32())]
    c["flag"] = r.u8()
    c["text"] = r.cstr()
    c["p4c"] = r.u32()


def ld_preset_manager(r, c):
    """FUN_1011c6e0"""
    c["names"] = [r.cstr() for _ in range(r.u32())]
    c["flag"] = r.u8()
    c["current"] = r.u32()


def ld_colour(r, c):
    """FUN_101b5c20"""
    ld_button(r, c)
    c["argb"] = r.raw(4)[::-1].hex()


def make_fixed(fmt):
    def ld(r, c):
        c["fields"] = struct.unpack_from("<" + fmt, r.d, r.p)
        r.p += struct.calcsize("<" + fmt)
    return ld


LOADERS = {
    "CInstCodeEdit": ld_code,
    "CInstEditFloat": ld_edit_float,
    "CInstEditInt": ld_edit_int,
    "CInstWirelessIn": ld_wireless_in,
    "CInstBitmapFile": ld_bitmap_file,
    "CInstWirelessOut": ld_wireless_out,
    "CInstModStartProps": ld_gui_area,
    "CInstButtonTrigger": ld_button,
    "CInstEditBool": ld_edit_bool,
    "CInstIndexSelector": ld_index_selector,
    "CInstIntArray": ld_int_list,
    "CInstCustomGraph": ld_int_list,
    "CInstStringArray": ld_string_array,
    "CInstMultiLineEdit": ld_multiline_edit,
    "CInstColourDialog": ld_colour_dialog,
    "CInstWaveFile": ld_wave_file,
    "CInstGuiPopupList": ld_cstr_field,  # FUN_101e9fe0
    "CInstGuiEdit": ld_cstr_field,  # FUN_101eb080
    "CInstStringGetAt": ld_cstr_field,  # FUN_101cf4b0
    "CInstTSwitchString": ld_cstr_field,  # FUN_10211960
    "CInstEditML": ld_cstr_field,  # FUN_10225890
    "CInstFloatArray": ld_float_array,
    "CInstFloatArray2": ld_float_array,  # FUN_101c2c50
    "CInstGraphNorm": ld_float_array,  # FUN_101e9770 (ver>=0x66)
    "CInstBitmapSH": ld_bitmap_inline,
    "CInstColour": ld_colour,
    "CInstPreset": ld_preset,
    "CInstPresetString": ld_preset_string,
    "CInstPresetManager": ld_preset_manager,
    "CInstEditString": ld_edit_string,
    "CInstModStart": ld_gui_area,
    "CInstGuiObject": ld_gui_area,
    "CInstAllIn": ld_allin,
    "CInstAllInProp": ld_allin,
    "CInstAllOut": ld_allout,
    "CInstAllOutProp": ld_allout,
}
LOADERS.update({k: make_fixed(v) for k, v in FIXED.items()})


# ---- structure ---------------------------------------------------------------------------------

def parse_component(r, depth):
    start = r.p
    t = r.u16()
    if t == 0xFFFF:
        return None
    cls, ser, load = TYPEMAP.get(t, ("?", "?", "?"))
    c = {"type": t, "class": cls, "offset": start}
    if t == 1:
        parse_module(r, c, depth)
        return c
    if ser not in BASE_SERIALIZE:
        raise ParseError(f"type {t} ({cls}) has own Serialize {ser} at {start:#x}: {r.peek()}")
    c["b0"] = r.u8()
    c["b1"] = r.u8()
    c["caption"] = r.cstr()
    if load != EMPTY_LOADER:
        fn = LOADERS.get(cls)
        if fn is None:
            raise ParseError(f"no loader for type {t} {cls} (slot23 {load}) at {start:#x}: {r.peek()}")
        fn(r, c)
    return c


def parse_schematic(r, depth):
    n = r.u8()
    if n == 0xFF:
        n = r.u16()
    comps = []
    for _ in range(n):
        comps.append(parse_component(r, depth + 1))
    nl = r.u16()
    links = []
    for _ in range(nl):
        links.append(parse_link(r))
    return comps, links


def parse_link(r):
    npts = r.u8()
    pts = [(r.u8(), r.u8()) for _ in range(npts)]
    s, sp, e, ep = r.u16(), r.u8(), r.i16(), r.u8()
    f0, f1 = r.u8(), r.u8()
    return {"from": s, "from_pin": sp, "to": e, "to_pin": ep, "points": pts, "flags": (f0, f1)}


def parse_module(r, c, depth):
    c["m0"] = r.f32()
    c["x"] = r.f32()
    c["y"] = r.f32()
    c["caption"] = r.cstr()
    c["b0"] = r.u8()
    c["b1"] = r.u8()
    c["children"], c["links"] = parse_schematic(r, depth)
    c["w"] = r.u32()
    c["h"] = r.u32()
    flags = r.u8()
    c["mflags"] = flags
    if flags & 1:
        c["m112"] = r.u16()
    c["panel_kind"] = r.u8()
    if r.u8():  # FUN_1014fbb0: front panel = ModStart + u16 + WirelessOut
        p = {}
        ld_gui_area(r, p)
        p["link_id"] = r.u16()
        ld_wireless_out(r, p)
        c["front_panel"] = p
    if r.u8():  # FUN_1014fcd0: properties panel = ModStartProps + WirelessOut
        p = {}
        ld_gui_area(r, p)
        ld_wireless_out(r, p)
        c["props_panel"] = p
    c["m111"] = r.u8()
    # ver>0x44: if the module has a front panel object (vfunc+0x3a8) -> two bytes (+0x10f, +0x110).
    # Empirically this is the case for panel_kind 1 and 3, not for 2.
    if c["panel_kind"] in (1, 3):
        c["m10f"] = (r.u8(), r.u8())
    c["m_last"] = r.u8()


def dump(c, ind=0):
    pad = "  " * ind
    if c is None:
        print(pad + "<null>")
        return
    extra = {k: v for k, v in c.items() if k not in ("children", "links", "type", "class", "offset", "caption")}
    print(f"{pad}[{c['type']:#x} {c['class']}] '{c.get('caption', '')}' @{c['offset']:#x} {extra}")
    for ch in c.get("children", []):
        dump(ch, ind + 1)


SHORT = {"CInstEditFloat": "Float", "CInstEditInt": "Int", "CInstEditString": "String",
         "CInstAllIn": "IN", "CInstAllOut": "OUT", "CInstCustom": "Module"}


def label(c):
    if c is None:
        return "<null>"
    name = SHORT.get(c["class"], c["class"].replace("CInst", ""))
    s = name
    if c.get("caption"):
        s += f" '{c['caption']}'"
    if "value" in c and not isinstance(c["value"], str):
        s += f" = {c['value']:.6g}"
    if c["class"] == "CInstCodeEdit" and "compiled" in c:
        o = c["compiled"]
        s += f" ins={[n for _, n in o['ins']]} outs={[n for _, n in o['outs']]}"
    if "fields" in c:
        s += f" {c['fields']}"
    return s


def dump_graph(c, path="", out=print):
    """Readable dump: numbered components and links per module."""
    path = f"{path}/{c.get('caption') or '?'}"
    kids = c.get("children", [])
    out(f"\n=== {path}   (@{c['offset']:#x})")
    for i, k in enumerate(kids):
        out(f"  #{i:<3} {label(k)}")
    for l in c.get("links", []):
        a = kids[l["from"]] if 0 <= l["from"] < len(kids) else None
        b = kids[l["to"]] if 0 <= l["to"] < len(kids) else None
        out(f"    #{l['from']}.{l['from_pin']} {label(a)}  -->  #{l['to']}.{l['to_pin']} {label(b)}")
    for k in kids:
        if k and k["class"] == "CInstCustom":
            dump_graph(k, path, out)


def main():
    data = Path(sys.argv[1]).read_bytes()
    start = int(sys.argv[2], 16) if len(sys.argv) > 2 else 0x102E91
    r = Reader(data, start)
    stack = []
    try:
        top = parse_component(r, 0)
        if "--graph" in sys.argv:
            dump_graph(top)
        else:
            dump(top)
    except ParseError as e:
        print("PARSE STOP:", e)


if __name__ == "__main__":
    main()

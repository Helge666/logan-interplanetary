"""Extract the embedded SynthMaker schematic from an exported plugin DLL.

The DLL must be UPX-unpacked first (upx -d). SynthMaker appends an overlay:
    payload | per entry: <u32 file_offset><u32 size><name><u32 name_len> | <u32 count> | "OSSM"
Every payload byte is rotated left by key[i % 4] bits; the payload is a ZIP
containing schematic.osm.

Usage: python -I extract_schematic.py <unpacked.dll> <out_dir>
"""
import io
import struct
import sys
import zipfile

KEY = (2, 4, 5, 3)


def pe_end(d):
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    nsec = struct.unpack_from("<H", d, pe + 6)[0]
    opt = struct.unpack_from("<H", d, pe + 20)[0]
    o, end = pe + 24 + opt, 0
    for _ in range(nsec):
        rs, rp = struct.unpack_from("<II", d, o + 16)
        end = max(end, rp + rs)
        o += 40
    return end


def main(dll, out_dir):
    d = open(dll, "rb").read()
    ov = d[pe_end(d):]
    assert ov[-4:] == b"OSSM", "no OSSM trailer"
    count = struct.unpack_from("<I", ov, len(ov) - 8)[0]
    assert count == 1, f"expected 1 entry, got {count}"
    name_len = struct.unpack_from("<I", ov, len(ov) - 12)[0]
    size = struct.unpack_from("<I", ov, len(ov) - 16 - name_len)[0]
    payload = ov[:size]

    out = bytearray(size)
    for lane, k in enumerate(KEY):
        table = bytes(((b >> k) | (b << (8 - k))) & 0xFF for b in range(256))
        out[lane::4] = payload[lane::4].translate(table)

    with zipfile.ZipFile(io.BytesIO(bytes(out))) as z:
        for zi in z.infolist():
            print(zi.filename, zi.file_size, zi.date_time)
        z.extractall(out_dir)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])

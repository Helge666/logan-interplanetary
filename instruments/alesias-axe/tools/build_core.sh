#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Build AX80Core (core/) against MAME's uPD7810 sources, the voice model (voice/), and the
# ax80_trace and ax80_render tools.
# MAME is not part of this repository yet: point MAME at a checkout (default: the one in the
# Ostrich working copy on the build host).  Run from instruments/alesias-axe.
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"
MAME="${MAME:-/data/coding/Ostrich-not-Emu/ostrich-not-emu/third_party/mame}"
OUT="${OUT:-$HERE/build-core}"
CXX="${CXX:-g++}"
mkdir -p "$OUT/obj"

INCS=(-I "$HERE/core/compat" -I "$HERE/core" -I "$HERE/voice" -I "$MAME/src/devices" -I "$MAME/src/lib/util" -I "$MAME/src/osd")
FLAGS=(-std=c++20 -O2 -g -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function -fno-strict-aliasing -fPIC)

SOURCES=(
  "$MAME/src/devices/cpu/upd7810/upd7810.cpp"
  "$MAME/src/devices/cpu/upd7810/upd7810_opcodes.cpp"
  "$MAME/src/devices/cpu/upd7810/upd7810_table.cpp"
  "$MAME/src/devices/cpu/upd7810/upd7810_dasm.cpp"
  "$MAME/src/lib/util/strformat.cpp"
  "$MAME/src/lib/util/disasmintf.cpp"
  "$HERE/core/compat/emu_shim.cpp"
  "$HERE/core/ax80_core.cpp"
  "$HERE/voice/ax80_voice.cpp"
)

OBJS=()
for s in "${SOURCES[@]}"; do
  o="$OUT/obj/$(basename "${s%.cpp}").o"
  if [ ! -f "$o" ] || [ "$s" -nt "$o" ] || [ -n "$(find "$HERE/core" "$HERE/voice" -name '*.h' -newer "$o" 2>/dev/null)" ]; then
    echo "  CXX $(basename "$s")"
    nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" -c "$s" -o "$o" &
    while [ "$(jobs -rp | wc -l)" -ge 5 ]; do wait -n || FAIL=1; done
  fi
  OBJS+=("$o")
done
for j in $(jobs -p); do wait "$j" || FAIL=1; done
if [ -n "${FAIL:-}" ]; then echo "build failed" >&2; exit 1; fi
ar rcs "$OUT/libax80core.a" "${OBJS[@]}"
nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" "$HERE/tools/ax80_trace/ax80_trace.cpp" "$OUT/libax80core.a" -o "$OUT/ax80_trace"
nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" "$HERE/tools/ax80_render/ax80_render.cpp" "$OUT/libax80core.a" -o "$OUT/ax80_render"
echo "built $OUT/ax80_trace and ax80_render"

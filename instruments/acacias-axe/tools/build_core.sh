#!/bin/bash
# SPDX-License-Identifier: BSD-3-Clause
#
# Build AX80Core (core/) against MAME's uPD7810 sources, the voice model (voice/), and the
# ax80_trace, ax80_render and ax80_tape tools.
# The MAME sources are in core/mame (MAME=<path> takes them from a full MAME tree instead).
# OUT is the build folder; CXX and AR may name a cross compiler (the plugin's "make win").
set -eu
HERE="$(cd "$(dirname "$0")/.." && pwd)"
MAME="${MAME:-$HERE/core/mame}"
OUT="${OUT:-$HERE/build-core}"
CXX="${CXX:-g++}"
AR="${AR:-ar}"
mkdir -p "$OUT/obj"

INCS=(-I "$HERE/core/compat" -I "$HERE/core" -I "$HERE/voice" -I "$HERE/tools/common" -I "$MAME/src/devices" -I "$MAME/src/lib/util" -I "$MAME/src/osd")
FLAGS=(-std=c++20 -O2 -g -Wall -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function -fno-strict-aliasing)
# mingw-w64 (Ostrich's flags): POSIX threads, a stack aligned for SSE in callbacks from the
# host, C99 printf.  Elsewhere position-independent code for the plugin's shared objects.
case "$("$CXX" -dumpmachine)" in
  *mingw*|*windows*) FLAGS+=(-posix -mstackrealign -D__USE_MINGW_ANSI_STDIO=1); EXE=.exe ;;
  *) FLAGS+=(-fPIC); EXE= ;;
esac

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
# Archive only when an object changed: a newer library makes the plugin's Makefile relink.
LIB="$OUT/libax80core.a"
STALE=0; [ -f "$LIB" ] || STALE=1
for o in "${OBJS[@]}"; do [ "$o" -nt "$LIB" ] && STALE=1; done
if [ $STALE = 1 ]; then rm -f "$LIB"; "$AR" rcs "$LIB" "${OBJS[@]}"; fi
if [ -n "${LIB_ONLY:-}" ]; then echo "built $OUT/libax80core.a"; exit 0; fi
nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" "$HERE/tools/ax80_trace/ax80_trace.cpp" "$OUT/libax80core.a" -o "$OUT/ax80_trace$EXE"
nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" "$HERE/tools/ax80_render/ax80_render.cpp" "$OUT/libax80core.a" -o "$OUT/ax80_render$EXE"
nice -n 19 "$CXX" "${FLAGS[@]}" "${INCS[@]}" "$HERE/tools/ax80_tape/ax80_tape.cpp" "$OUT/libax80core.a" -o "$OUT/ax80_tape$EXE"
echo "built $OUT/ax80_trace, ax80_render and ax80_tape"

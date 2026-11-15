#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The licence texts the binaries' parts ask to travel with them, into a folder of a release
# zip (tools/ci/package.sh).
#
#   ci/licenses.sh <folder>
#   DPF=<path>   the DPF checkout the plugin was built with (default: the submodule)

set -euo pipefail
cd "$(dirname "$0")/.."
out="${1:?folder}"
mkdir -p "$out"
dpf="${DPF:-../../third_party/dpf}"

cp core/mame/LICENSE "$out/MAME-uPD7811-BSD-3-Clause.txt"
cp "$dpf/LICENSE" "$out/DPF-ISC.txt"
cp "$dpf/dgl/src/pugl-upstream/COPYING" "$out/pugl-ISC.txt"
cp "$dpf/dgl/src/nanovg/LICENSE.txt" "$out/NanoVG-zlib.txt"
cp "$dpf/dgl/src/resources/LICENSE-DejaVuSans.ttf.txt" "$out/DejaVuSans.txt"
cp "$dpf/distrho/src/jackbridge/rtaudio/LICENSE" "$out/RtAudio.txt"
cp "$dpf/distrho/src/jackbridge/rtmidi/LICENSE" "$out/RtMidi.txt"

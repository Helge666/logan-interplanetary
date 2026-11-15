#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The release zips of Acacia's Axe, after Ostrich's tools/ci/package.sh: AcaciasAxe-Windows.zip
# and AcaciasAxe-Linux.zip, each with the plugin, the standalone, VERSION.txt, INSTALL.txt,
# README.md, LICENSE and the licence texts of what the binaries contain (folder licenses).
# Run on the build host after `make` and `make win` in plugin/.
#
#   tools/package_release.sh <version> <out folder>
#   DPF=<path>   the DPF checkout the plugin was built with (default: the submodule)
#   COMMIT=<id>  the commit built, where the folder is no git checkout
set -euo pipefail
version="${1:?version}"
mkdir -p "${2:?out folder}"; out="$(cd "$2" && pwd)"
here="$(cd "$(dirname "$0")/.." && pwd)"
dpf="${DPF:-$here/../../third_party/dpf}"
commit="${COMMIT:-$(git -C "$here" rev-parse --short HEAD 2>/dev/null || echo unknown)}"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT

roms_and_more() {
	cat <<'EOF'
You need your own ROM images: MAME's ax80.zip (the uPD7811 mask ROM and the program EPROM,
revision I, K or L) or the images from it. The first time, the panel asks for them: click
CHOOSE FILE and pick ax80.zip; they are copied to the folder above. No ROMs are included,
and none ever will be. The status line under the panel says which ROMs it found, or where
it looked.

Playing, the browser, bank files, names and the tape: README.md.
Source and reports: https://github.com/Helge666/logan-interplanetary/tree/main/instruments/acacias-axe

Acacia's Axe runs the unit's firmware on MAME's uPD7811 emulation (BSD-3-Clause). The
plugin is GPL-3.0-or-later (LICENSE); the licence texts of its parts are in the folder
licenses. "Akai" and "AX-80" are trademarks of their owners; this project is not affiliated
with Akai.
EOF
}

install_text() {
	case "$1" in
	windows) cat <<'EOF'
Acacia's Axe for Windows (64-bit)

VST3: copy the folder AcaciasAxe.vst3 to
  C:\Program Files\Common Files\VST3\
CLAP: copy AcaciasAxe.clap to
  C:\Program Files\Common Files\CLAP\
Standalone: AcaciasAxe.exe, anywhere.

ROMs go in
  C:\ProgramData\LOGAN Interplanetary\Acacias Axe\roms\

EOF
	;;
	linux) cat <<'EOF'
Acacia's Axe for Linux (x86-64)

VST3: copy the folder AcaciasAxe.vst3 to ~/.vst3/
CLAP: copy AcaciasAxe.clap to ~/.clap/
Standalone: AcaciasAxe (JACK), anywhere.

ROMs go in
  ~/.local/share/LOGAN Interplanetary/Acacias Axe/roms/

EOF
	;;
	esac
	roms_and_more
}

licenses() {
	local to="$1"
	mkdir -p "$to"
	cp "$here/core/mame/LICENSE" "$to/MAME-uPD7811-BSD-3-Clause.txt"
	cp "$dpf/LICENSE" "$to/DPF-ISC.txt"
	cp "$dpf/dgl/src/pugl-upstream/COPYING" "$to/pugl-ISC.txt"
	cp "$dpf/dgl/src/nanovg/LICENSE.txt" "$to/NanoVG-zlib.txt"
	cp "$dpf/dgl/src/resources/LICENSE-DejaVuSans.ttf.txt" "$to/DejaVuSans.txt"
	cp "$dpf/distrho/src/jackbridge/rtaudio/LICENSE" "$to/RtAudio.txt"
	cp "$dpf/distrho/src/jackbridge/rtmidi/LICENSE" "$to/RtMidi.txt"
}

pack() {   # pack <zip> <section> <path...>
	local zip="$1" section="$2"; shift 2
	local dir="$stage/$section"
	mkdir -p "$dir"
	cp -r "$@" "$dir/"
	printf "Acacia's Axe\nversion  %s\ncommit   %s\n" "$version" "$commit" > "$dir/VERSION.txt"
	install_text "$section" > "$dir/INSTALL.txt"
	cp -r "$here/README.md" "$here/LICENSE" "$here/docs" "$dir/"
	licenses "$dir/licenses"
	if [ "$section" = windows ]; then          # Notepad wants CRLF
		sed -i 's/$/\r/' "$dir/INSTALL.txt" "$dir/VERSION.txt"
	fi
	rm -f "$out/$zip"
	( cd "$dir" && zip -q -r -y "$out/$zip" . )
	echo "--- $zip"
	unzip -l "$out/$zip"
}

p="$here/plugin"
pack AcaciasAxe-Windows.zip windows "$p/bin-win/AcaciasAxe.vst3" "$p/bin-win/AcaciasAxe.clap" "$p/bin-win/AcaciasAxe.exe"
pack AcaciasAxe-Linux.zip linux "$p/bin/AcaciasAxe.vst3" "$p/bin/AcaciasAxe.clap" "$p/bin/AcaciasAxe"

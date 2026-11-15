#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The release zips of an instrument, from its builds: <NAME>-Windows.zip and
# <NAME>-Linux.zip, each with VERSION.txt, INSTALL.txt (ci/release-text.sh), LICENSE,
# README.md (with its docs/ pictures), THIRD-PARTY.md if there is one, and the licence texts
# (ci/licenses.sh). From Ostrich != Emu's tools/ci/package.sh.
#
#   tools/ci/package.sh <instrument> <version> <out folder>
#   COMMIT=<id>  the commit built, where the folder is no git checkout (the build host's copy)
set -euo pipefail
. "$(dirname "$0")/common.sh"
load_instrument "${1:?instrument}"; version="${2:?version}"
mkdir -p "${3:?out folder}"; out="$(cd "$3" && pwd)"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
commit="${COMMIT:-$(git -C "$ROOT" rev-parse HEAD)}"

pack() {   # pack <zip> <section> <path...>
	local zip="$1" section="$2"; shift 2
	local dir="$stage/$section" f
	mkdir -p "$dir"
	cp -r "$@" "$dir/"
	printf '%s\nversion  %s\ncommit   %s\n' "$TITLE" "$version" "$commit" > "$dir/VERSION.txt"
	"$IDIR/ci/release-text.sh" "$section" > "$dir/INSTALL.txt"
	for f in LICENSE README.md THIRD-PARTY.md docs; do
		[ -e "$IDIR/$f" ] && cp -r "$IDIR/$f" "$dir/"
	done
	"$IDIR/ci/licenses.sh" "$dir/licenses"
	if [ "$section" = windows ]; then          # Notepad wants CRLF
		sed -i 's/$/\r/' "$dir/INSTALL.txt" "$dir/VERSION.txt"
	fi
	rm -f "$out/$zip"
	( cd "$dir" && zip -q -r -y "$out/$zip" . )
	echo "--- $zip"
	unzip -l "$out/$zip"
}

pack "$NAME-Windows.zip" windows \
	"$PDIR/bin-win/$NAME.vst3" "$PDIR/bin-win/$NAME.clap" "$PDIR/bin-win/$NAME.exe"
pack "$NAME-Linux.zip" linux \
	"$PDIR/bin/$NAME.vst3" "$PDIR/bin/$NAME.clap" "$PDIR/bin/$NAME"

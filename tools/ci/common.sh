# SPDX-License-Identifier: GPL-3.0-or-later
# Sourced by the other tools/ci scripts: the repository root, and an instrument's ci.conf.
# From Ostrich != Emu's tools/ci (Helge666/ostrich-not-emu); here an instrument's slug is its
# folder name (acacias-axe), and only instruments with a ci/ci.conf are built.
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"

load_instrument() {   # load_instrument <slug>   (acacias-axe)
	SLUG="$1"
	IDIR="$ROOT/instruments/$SLUG"
	[ -f "$IDIR/ci/ci.conf" ] || { echo "no instrument $SLUG (instruments/$SLUG/ci/ci.conf)" >&2; exit 2; }
	# shellcheck disable=SC1091
	. "$IDIR/ci/ci.conf"
	PDIR="$IDIR/$PLUGIN"          # where the plugin's Makefile is, with bin/ and bin-win/
}

all_instruments() {
	local d
	for d in "$ROOT"/instruments/*/ci/ci.conf; do basename "$(dirname "$(dirname "$d")")"; done
}

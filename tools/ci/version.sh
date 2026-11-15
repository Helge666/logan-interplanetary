#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# An instrument's version for a CI run, from its source: getVersion()'s d_version(x, y, z)
# in the file VERSION_SRC of its ci.conf names.
#
#   tools/ci/version.sh <instrument> <ref>
#
# A release tag (<tag>-v1.2.3, <tag>-preview-1.2.3) must name the source's version, or the
# binaries would report another one than the release says; then this fails. Otherwise:
# <version>-<commits>-g<hash>.
set -euo pipefail
. "$(dirname "$0")/common.sh"
load_instrument "${1:?instrument}"; ref="${2:?ref}"

src="$(sed -n 's/.*d_version( *\([0-9]*\), *\([0-9]*\), *\([0-9]*\) *).*/\1.\2.\3/p' \
	"$IDIR/$VERSION_SRC" | head -1)"
[[ "$src" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || { echo "no version found in $SLUG's source (got '$src')" >&2; exit 1; }

case "$ref" in
	refs/tags/"$TAG"-v*)        v="${ref#refs/tags/$TAG-v}" ;;
	refs/tags/"$TAG"-preview-*) v="${ref#refs/tags/$TAG-preview-}" ;;
	*) echo "$src-$(git -C "$ROOT" rev-list --count HEAD)-g$(git -C "$ROOT" rev-parse --short HEAD)"; exit 0 ;;
esac
if [ "$v" != "$src" ]; then
	echo "tag ${ref#refs/tags/} names $v, but $SLUG's source says $src" >&2; exit 1
fi
echo "$v"

#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
#
# The install instructions, in one place: INSTALL.txt in each zip, and the release notes.
#
#   ci/release-text.sh windows|linux
#   ci/release-text.sh notes VERSION
#
# What is new in a version goes to ci/changes/<version>.md (the workflow adds it).

set -euo pipefail

roms() {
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

windows() {
	cat <<'EOF'
Acacia's Axe for Windows (64-bit)

VST3: copy the folder AcaciasAxe.vst3 to
  C:\Program Files\Common Files\VST3\
CLAP: copy AcaciasAxe.clap to
  C:\Program Files\Common Files\CLAP\
Standalone: AcaciasAxe.exe, anywhere.

ROMs go in
  C:\ProgramData\LOGAN Interplanetary\Acacias Axe\roms\

EOF
	roms
}

linux() {
	cat <<'EOF'
Acacia's Axe for Linux (x86-64)

VST3: copy the folder AcaciasAxe.vst3 to ~/.vst3/
CLAP: copy AcaciasAxe.clap to ~/.clap/
Standalone: AcaciasAxe (JACK), anywhere.

ROMs go in
  ~/.local/share/LOGAN Interplanetary/Acacias Axe/roms/

EOF
	roms
}

notes() {
	local version="$1"
	cat <<EOF
Acacia's Axe ${version}: an emulation of the Akai AX-80 (1984), the eight-voice hybrid
polysynth. It runs the unit's original firmware on emulated µPD7811 processors (MAME's CPU
emulation) and models the analog voices after the schematics.

| File | Platform | Contents |
|---|---|---|
| \`AcaciasAxe-Windows.zip\` | Windows x86-64 | VST3, CLAP, standalone |
| \`AcaciasAxe-Linux.zip\` | Linux x86-64 | VST3, CLAP, standalone (JACK) |

Each zip has an INSTALL.txt. You need your own ROM images (MAME's \`ax80.zip\`); none are
included.

## What it does

- The 32 factory programs and banks A and B (64 user programs), saved with the session.
- One fader per parameter; a fader being moved shows its name and value in the display.
- A program browser: factory programs by type, banks A and B, search, write to a slot,
  rename, bank files, tape.
- Names for user programs, kept in the session and in \`.axbank\` bank files.
- The cassette interface with WAV files: load old AX-80 tapes, verify, save banks to a tape
  a real unit can read, about 20 times faster than real time.
- Cursor up/down step through the programs.
- The unit's pots (TUNE, OUTPUT, PITCH BEND, MODULATION) and its M.WHEEL OSC/VCF keys.
- DUAL: a second AX-80 of its own on the right channel.

## How well tested

- **Windows VST3:** tested in Cubase by the author.
- **Everything else** (CLAP, standalone programs, Linux): builds, and an automatic test
  loads the Linux CLAP once (without ROMs or panel); little or no use yet.
- Some analog values are estimates, judged by ear; there was no unit to measure.

Please report what works and what does not (DAW, OS, format) as an
[issue](https://github.com/Helge666/logan-interplanetary/issues), naming Acacia's Axe.
EOF
}

case "${1:-}" in
	windows) windows ;;
	linux)   linux ;;
	notes)   notes "${2:?version}" ;;
	*) echo "usage: $0 windows|linux|notes VERSION" >&2; exit 2 ;;
esac

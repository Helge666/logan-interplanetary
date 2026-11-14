# LOGAN Interplanetary

## About the project

The home of the LOGAN Interplanetary instruments: emulations of vintage instruments whose sound
comes mostly from analog circuits, modelled from schematics and measurements. One folder per
instrument under `instruments/`; each has its own README.md and, where needed, AGENTS.md with
what is particular to it. Read this file first, then the instrument's.

| Folder | Instrument |
|---|---|
| `instruments/string-theory-2` | String Theory II: Hohner/Logan String Melody II (JUCE 8, CMake), formerly "Logan Runs" |
| `instruments/alesias-axe` | Alesia's Axe: Akai AX-80 (DPF, Make; firmware + analog model) |
| `tools/` | scripts for all instruments |
| `shared/` | DPF building blocks and the CLAP render tool, copied from Ostrich |
| `third_party/dpf` | the DPF fork, tag `logan-2` (submodule) |

The sibling umbrella **Ostrich != Emu** (`C:\Users\helge\Apps\Ostrich-not-Emu`, repo
`Helge666/ostrich-not-emu`) holds the instruments that run the unit's own firmware. Both share
the DPF fork (branch `logan`, see Ostrich's DPF-LOGAN.md). Before writing a building block
(standalone bar, MIDI input, install or CI script, render tool), look there first: copy and
adapt it rather than inventing a second one. A block moves into a repository of its own only
once two plugins really share it.

## Local layout (outside the repository)

```
C:\Users\helge\Apps\Logan Interplanetary\
  logan-interplanetary\     this repository
  research\<slug>\          schematics, manuals, recordings, the user's large graphics sources: NEVER in the repo
  work\<slug>\              A/B listening files, GUI deliveries, logs
  builds\  backup\          release builds; bundles of the old repositories
  MIGRATION.md              how the umbrella came about (14.11.2026)
```

The build host keeps the same layout under `/data/coding/Logan-Interplanetary/`.

## Rules for all instruments

- **Never commit manufacturer data**: no schematic, service manual, firmware, recording of a real
  unit, not even briefly; the same for third-party plugins and data extracted from them.
  Recordings of the emulation stay out too. Check `git status` before every commit.
- **Respect every licence.** Keep third-party notices. New files say their licence in the first
  line where the format allows it.
- Make commits; do not push to GitHub. Pushing is done together with the owner. Pushing to the
  build host (`git push kk2 main`) to build there is fine.
- Do not contact other developers or projects; anything for upstream only with the owner.
- Compile on the build host with at most `-j5` and `nice -n 19`; it stays responsive. Change no
  audio or video settings there and open no audio device (it streams its desktop); listening and
  DAW tests happen on the owner's Windows machine (Cubase).
- Ask before drawing windows on the owner's desktop.
- Do not offer to run commands as root; say what needs installing.
- No manufacturer logos and nothing that looks like the manufacturer's own product; names of
  units are used only to say what is emulated.
- **Never change** a plugin's VST3 class id (JUCE: `PLUGIN_MANUFACTURER_CODE`/`PLUGIN_CODE`),
  CLAP id, or the type/format of its saved state: hosts and saved projects find the plugin and
  its settings by them. Product names may change.
- Sound decisions are made by ear: give the owner one A/B file per variant, the reference first,
  the variant named in the file name (`work/<slug>/ab/`).
- Conversation in German; documentation and code comments in English (existing German documents
  stay as they are).

## Facts that are easy to get wrong

- Build host: kellerkind2 (`kk2`), Ubuntu 24.04. It cannot reach GitHub by SSH; pushes go from
  the owner's Windows machine.
- Windows builds run locally (MSVC, VS Build Tools 2022) with the instrument's CMake presets.
  Keep build folders short: MSBuild fails with paths over 260 characters.
- `tools\install-plugins.ps1` links `C:\Program Files\Common Files\VST3\<Name>.vst3` to the
  instrument's `deploy\` folder (one UAC prompt), so every build reaches the DAW at once.
- Commits use the GitHub noreply address; never the owner's private address.

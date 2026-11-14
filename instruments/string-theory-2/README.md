# String Theory II

Emulation of the Hohner/Logan String Melody II string machine as a VST3 instrument (Windows, Linux),
built from the original service schematic and measurements of real units. Part of
[LOGAN Interplanetary](../../README.md). Until 14.11.2026 the project was called "Logan Runs".

- Concept and plan: [ARCHITEKTUR.md](ARCHITEKTUR.md)
- Schematic analysis: [reverse_engineering/SCHALTPLAN.md](reverse_engineering/SCHALTPLAN.md)
- Measurements: [analysis/AUDIOANALYSE.md](analysis/AUDIOANALYSE.md)
- Reverse engineering of the old emulation (StringConcerto II): [reverse_engineering/ERGEBNISSE.md](reverse_engineering/ERGEBNISSE.md)
- Parked items: [BACKLOG.md](BACKLOG.md), Linux test notes: [LINUX.md](LINUX.md)

## Build

Requirements: CMake ≥ 3.25, Git. JUCE 8 and Catch2 are fetched automatically (pinned versions).
Run the commands in this folder.

Windows (Visual Studio 2022 / Build Tools):

```bash
cmake --preset windows
```

```bash
cmake --build --preset windows-release
```

```bash
ctest --preset windows
```

Linux (Ninja; needs ALSA, FreeType, fontconfig and X11 development packages):

```bash
cmake --preset linux
```

```bash
cmake --build --preset linux-release
```

```bash
ctest --preset linux
```

Outputs are in `build/<preset>/src/plugin/StringTheory2_artefacts/Release/` (the renderer in `build/<preset>/tools/render/`):

- `VST3/String Theory II.vst3`: also copied after every build to `deploy/` (Windows) or `~/.vst3` (Linux)
- `Standalone/`: standalone application for testing without a DAW
- Offline renderer: `logan_render <score.txt> <out.wav> [--sr 48000]`, one note per line: `<start_s> <midi_note> <duration_s>`

## Testing in a DAW (Windows)

Every build copies the plugin to `deploy/`. Link the system VST3 folder to it once (one UAC prompt);
afterwards every build is picked up by the DAW:

```powershell
..\..\tools\install-plugins.ps1
```

Close the plugin in the DAW before building, otherwise Windows keeps the DLL locked and the copy fails.

## Never change

The plugin codes `LgIp`/`LSt2` (they make the VST3 class id) and the type `StringTheory2` of the
saved state: projects find the plugin and its settings by them. (Builds named "Logan Runs", before
14.11.2026, had other codes; their projects do not load String Theory II.)

## Repository contents

- `ui/`: the plugin GUI (web page in a WebView), see `ui/README.md`

Third-party reference material (recordings, service schematic PDF, the old plugin DLL and data
extracted from it) is kept outside the repository in `research/string-theory-2/` of the umbrella
folder, A/B listening files in `work/string-theory-2/ab/`; see the root AGENTS.md.

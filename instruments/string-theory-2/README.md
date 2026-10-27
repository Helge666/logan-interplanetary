# Logan Runs

Emulation of the Hohner/Logan String Melody II as a VST3 instrument (Windows, Linux), built
from the original service schematic and measurements of real units.

- Concept and plan: [ARCHITEKTUR.md](ARCHITEKTUR.md)
- Schematic analysis: [reverse_engineering/SCHALTPLAN.md](reverse_engineering/SCHALTPLAN.md)
- Measurements: [analysis/AUDIOANALYSE.md](analysis/AUDIOANALYSE.md)
- Reverse engineering of the old emulation (StringConcerto II): [reverse_engineering/ERGEBNISSE.md](reverse_engineering/ERGEBNISSE.md)

## Build

Requirements: CMake ≥ 3.25, Git. JUCE 8 and Catch2 are fetched automatically (pinned versions).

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

Outputs are in `build/<preset>/src/plugin/LoganRuns_artefacts/Release/` (the renderer in `build/<preset>/tools/render/`):

- `VST3/Logan Runs.vst3`: copy into the system VST3 folder
- `Standalone/`: standalone application for testing without a DAW
- Offline renderer: `logan_render <score.txt> <out.wav> [--sr 48000]`, one note per line: `<start_s> <midi_note> <duration_s>`

## Repository contents

Third-party reference material (recordings, service schematic PDF, the old plugin DLL and data
extracted from it) is kept locally only and excluded from Git, see `.gitignore`.

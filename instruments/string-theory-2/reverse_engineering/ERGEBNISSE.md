# StringConcerto II – Reverse Engineering

Stand: 27.10.2026. Quelle: `original_emulation/StringConcerto_II.dll` (FL SynthMaker VST2-Export von „G-Storm Electro“, DLL gebaut am 13.06.2011, Patch gespeichert am 11.07.2012).

## Werkzeuge in diesem Ordner

| Datei | Zweck |
|---|---|
| `extract_schematic.py` | holt das Patch aus der (mit `upx -d` entpackten) DLL → `schematic.osm` |
| `osm_parse.py` | Parser für das `.osm`-Binärformat; `--graph` gibt Module, Komponenten und Verbindungen aus |
| `typemap.tsv` | Typ-ID → SynthMaker-Klasse → Lade-Funktionen in der DLL |
| `export_code.py`, `annotate_asm.py` | exportieren die kompilierten DSP-Code-Blöcke und kommentieren das Disassembly mit Variablennamen |
| `schematic_graph.txt` | kompletter Graph (20.292 Komponenten, 1.691 Module) |
| `module_tree.txt`, `top_level.txt`, `osc_graph.txt`, `ens_graph.txt` | Auszüge daraus |
| `code_blocks/` | alle 12 Code-Blöcke als `.bin`, `.json` (Variablen) und `.asm` (kommentiert) |
| `preset_table.md` | die 11 Werks-Presets mit umgerechneten Werten |

Reproduzieren:

```bash
python -I extract_schematic.py unpacked/StringConcerto_II.dll .
python -I osm_parse.py schematic.osm 102e91 --graph > schematic_graph.txt
python -I export_code.py schematic.osm code_blocks
```

## Container und Verschleierung

- Am Ende der DLL hängt ein Overlay: `payload | <u32 offset><u32 size>"mod.vst"<u32 7> | <u32 count=1> | "OSSM"`.
- Jedes Payload-Byte ist um `key[i % 4]` Bit nach links rotiert, mit `key = (2, 4, 5, 3)`. Zurückrotiert ergibt sich ein ZIP mit `schematic.osm`.

## Das .osm-Format (MFC-CArchive, little endian)

Strings sind MFC-CStrings: `u8 len` (bei `0xFF` folgt `u16`). Die Formatversion ist neu genug, dass alle versionsabhängigen Felder vorhanden sind.

- **Kopf:** Name, Autor, Bildtabelle (15 PNGs). Das Wurzelmodul beginnt bei Offset `0x102e91`.
- **Komponente** (`FUN_10121e50`, `FUN_10126bc0`): `u16 typ` (`0xFFFF` = leer), `u8 x`, `u8 y`, `CString caption`, danach typeigene Daten (vtable-Slot +0x5c). 427 Klassen haben keine eigenen Daten.
- **Modul** (Typ 1, `CInstCustom`, `FUN_10110780`):
  - `f32, f32 x, f32 y, CString name, u8, u8`, danach eine **Komponentenliste** (`u8 n`, bei `0xFF` `u16 n`) und eine **Linkliste** (`u16 n`).
  - Danach `u32 w, u32 h, u8 flags [&1: u16], u8 panel_kind, bool frontpanel [GUI-Fläche + u16 + WirelessOut], bool propspanel [GUI-Fläche + WirelessOut], u8 [panel_kind 1/3: 2 Bytes], u8`.
- **Link** (`FUN_10164630`): `u8 n_punkte, n×(u8,u8), u16 von, u8 von_pin, i16 nach, u8 nach_pin, u8, u8`. Mehrere Links auf denselben Stream-Eingang werden summiert.
- **Code-Komponente** (`CInstCodeEdit`, `FUN_101fb3f0`/`FUN_1024dd20`):
  - Der Quelltext ist im Export **nicht** enthalten, nur zwei kompilierte Objekte (vermutlich SSE und SSE2).
  - Jedes Objekt enthält Ein- und Ausgänge, die Variablen (`CVarFloat`/`CVarInt`/`CVarFloatArray`: Name, Startwert, Datenoffset, Relokationen) und vier Codesektionen.
  - Der Code adressiert Variablen als `[ebp+offset]` und rechnet immer 4 Kanäle parallel (SSE, „Mono4“).
- **Preset-Parameter** (`CInstPreset`, `FUN_101ef010`): `u32 n, n×f32` (ein Wert pro Preset-Slot), danach Flags und der aktuelle Wert.

Unsicher sind noch ein paar Feldgrößen, die nur aus der Byte-Position erschlossen sind (z. B. `m112` als u16, die 2 Bytes bei `panel_kind` 1/3). Der Parser geht damit aber exakt bis zum Dateiende auf.

## Signalfluss der alten Emulation

```
Phase (12 Master-Rampen C..H, MIDI-Pitch 0..11) ──sync──┐
OSC: je Taste eine DynRamp (naiver Sägezahn), MIDI 36..108  ◄┘
  └► Busse "Violin/Viola/Cello × Treble/Bass" (Oktav-Lagen derselben Oszillatoren)
       └► HV Trig/ENV: pro Taste AR-Hüllkurve × Registerpegel (Wireless ViolinTreb …)
            └► Filter: 3× SVF-Hochpass @ PitchToFreq(32) ≈ 52 Hz, Res 0
                       4× SVF-Tiefpass @ PitchToFreq(111) ≈ 3,95 kHz, Res 0.1
Bass Module (mono, Tasten 36–47) ──× BassBass ──────────────►┘
                 └► LoganBBD Ens (Modus aus ThreeWay, Stereo-Schalter)
                       └► StereoClip (hartes Clipping ±0,99) └► L/R
```

### Tongenerator
- 73 unabhängige `DynRamp`-Oszillatoren mit gleichstufiger Stimmung (`PitchToFreq`), gruppiert in 4er-Pakete (Mono4).
- Für Oktavkohärenz wie bei einer Teilerkette synchronisiert `Phase` alle Oszillatoren eines Notennamens auf eine gemeinsame Master-Rampe (`DynGreaterEqual` → Sync).
- Die Sägezähne sind **nicht bandbegrenzt**, sie aliasen also. Das Original arbeitet mit Rechteck- und Pulsflanken aus MK50240 und Teilern.

### Hüllkurven (`HV Trig/ENV`, `AR ENV`, `EnvScaling`)
- Für jede Taste läuft ein Zähler im **100-Hz-Takt** (`Ticker100`).
- Attack- und Release-Schritte = `1 + 200·Regler`, also 10 ms … 2,01 s, mit **linearem** Verlauf.
- Danach wird über 40 ms geglättet (`Dezip2`, „Transition time (ms)“ = 40).
- Im Original sind es RC-Hüllkurven, also exponentiell und analog.

### Filter (Code-Block `SVF3`)
- Chamberlin-State-Variable-Filter mit 3× Oversampling, der Ausgang ist der Mittelwert über drei Durchläufe.
- `f = 2·sin(x)` per Taylor-Reihe 7. Ordnung, `q = 1 − resonance`, `cutoff` begrenzt auf [0,000453, 1].
- **Es gibt nur dieses eine globale Filter, keine Formantfilter pro Register.** Im Original formen LM3900-Filter jedes Register einzeln (Mod 117).

### Bass (`Bass Module`)
- Monophon auf den Tasten 36–47 (eine Oktave, Notenpriorität über `IntMax`), eine `DynRamp` eine Oktave tiefer (−12).
- Danach SVF-Tiefpass @ PitchToFreq(68) ≈ 415 Hz, Pegel 0,08.

### Ensemble (`LoganBBD Ens`)
- **Delay-Code** (`code_blocks/01_…Interpolated_Delay.asm`):
  - Ringpuffer mit 250 Samples (`MAXDELAY`), Delay = `floor(d) + frac`.
  - **Allpass-Interpolation**: `a = (1−frac)/(1+frac)`, `y = x[n−D−1] + a·(x[n−D] − y_prev)`.
- **Drei Delays mit LFO-Modulation** (Werte in **Samples**, also abhängig von der Samplerate):

  | Delay | Basis | Modulation | Phase |
  |---|---|---|---|
  | 1 | 80 | `+ 64·(Tri₀.₆Hz + 0,24·Sin₆Hz)` | 0° |
  | 2 | 100 | `+ 64·(Tri₀.₆Hz + 0,24·Sin₆Hz)` | 240° (0,667) |
  | 3 | 120 | `+ 64·0,24·Sin₆Hz` | 120° (0,333) |

  Ein dritter Dreieck-LFO bei 120° wird zwar erzeugt, ist aber **nicht verdrahtet**, vermutlich ein Versehen.
- Die LFO-Frequenzen 6 Hz und 0,6 Hz und die drei Phasen 0°/120°/240° stimmen mit Mod 121 im Schaltplan überein.
- **Modi** (`ThreeWay`, Zustand 1–3): 1 = trocken, 2 = nur Delay 3, 3 = alle drei Delays.
- **Ausgang:** Bei Stereo „an“ geht Delay 1 nach links und Delay 2 nach rechts, Delay 3 /2 auf beide Seiten. Bei „aus“ werden alle /2 auf beide Seiten gemischt.
- Die fünf Hardware-Modi (O/ACC/SOLO/ORCH/ORGAN) bildet die alte Emulation **nicht** ab, es gibt nur diese drei.

### Regler
- Registerregler sind **invertiert** (`MinMax`: Min 1, Max 0), der Pegel ist `1 − Wert`. Das entspricht den Zugriegeln der Hardware.
- Attack- und Sustain-Regler sind direkt (0…1).
- Alle elf Werks-Presets: siehe `preset_table.md`.

## Was das für die neue Emulation heißt

Diese Punkte erklären plausibel, warum die alte Emulation „sehr gut, aber nicht ganz“ klingt, und hier setzen wir an:

1. **Oszillatoren:** naive Sägezähne mit Aliasing → bandbegrenzte Rechteck- und Pulsflanken aus Top-Octave-Generator und Teilern, Fußlagen wie im Schaltplan.
2. **Formanten:** ein globales Filter statt drei Formantnetzwerken → Filter pro Register nach Mod 117 (LM3900).
3. **Hüllkurven:** linear mit 100-Hz-Steuerrate → exponentielle RC-Hüllkurven auf Audio-Rate, inklusive Diodentastung.
4. **Ensemble:** Delays in Samples (bei 48/96 kHz kürzer), nur 3 Modi, ein LFO nicht verdrahtet → BBD-Modell mit Zeiten in ms, Clock-Rauschen, Kompander und Anti-Aliasing-Filter, alle fünf Modi.
5. **Ausgang:** hartes Clipping am Ausgang → analoge Ausgangsstufe bzw. sanfte Sättigung.
6. **Charakter:** Rauschen und Brummen (laut Kebu „das rauschendste Gerät“) und Bauteilstreuung fehlen ganz.

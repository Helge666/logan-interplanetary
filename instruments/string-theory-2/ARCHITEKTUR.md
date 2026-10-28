# Logan Runs – Architekturvorschlag VST3

Stand: 27.10.2026.
Grundlagen:
- `reverse_engineering/SCHALTPLAN.md`: was die Hardware tut
- `analysis/AUDIOANALYSE.md`: gemessene Werte
- `reverse_engineering/ERGEBNISSE.md`: was die alte Emulation falsch macht

## 1 Ziele und harte Anforderungen

1. **Klang zuerst:** Der Aufbau folgt dem Signalweg der Hardware. Jede Stufe ist einzeln gegen Schaltplan und Messung prüfbar.
2. **Samplerate-unabhängig:** Alle Zeiten intern in s/ms, Frequenzen in Hz, Filterkoeffizienten pro Samplerate neu berechnet. Ein automatischer Test vergleicht Renderings bei 44,1 / 48 / 88,2 / 96 / 192 kHz.
3. **Echtzeitfest:** keine Allokation, keine Locks und kein I/O im Audio-Thread. Parameter werden geglättet, Denormals unterdrückt.
4. **Echte Polyphonie wie im Original:** jede der 49+ Tasten mit eigener Hüllkurve, alle Teiler laufen frei und durchgehend (phasenstarr wie die Hardware).
5. **Charakter steuerbar:** Rauschen, Brummen, Bauteilstreuung und Drift einzeln regelbar, von „Original“ bis „sauber“. Dazu ein optionales Noise-Gate.
6. **Klare Trennung von DSP, Plugin-Hülle und GUI:** Die GUI kennt nur Parameter-IDs und einen schmalen Statuskanal, so lässt sich deine GUI ohne Eingriff in den DSP-Kern einbinden.
7. **Zusatzfunktionen:** verschiebbarer Bass-Split, MIDI-Oktavlage, optional Stereo-Ensemble.

## 2 Technologie

| Thema | Vorschlag | Begründung |
|---|---|---|
| Sprache | C++20 | Echtzeit-DSP, SIMD, alle Plugin-SDKs |
| Framework | **JUCE 8** (CMake) | VST3/AU/LV2/Standalone aus einer Codebasis; Windows + Linux (+ macOS); WebView-GUI möglich; ausgereift |
| Formate | **VST3** + Standalone; optional CLAP (über clap-juce-extensions), LV2 für Linux | Standalone hilft beim Testen ohne DAW |
| Build | CMake + MSVC (VS Build Tools 2022, vorhanden) unter Windows; g++ 13 + Ninja auf kellerkind2 | beides schon installiert |
| Tests | Catch2 (Unit-Tests DSP) + Python-Messskripte aus `analysis/` (Klangvergleich) | Wiederverwendung der Analyse |
| Versionierung | Git-Repository für das Projekt | bisher keins |

**Lizenz:** JUCE 8 ist unter AGPLv3 oder einer kommerziellen Lizenz verfügbar (mit kostenloser Starter-Stufe bis zu einer Umsatzgrenze). Für privaten oder Open-Source-Einsatz reicht AGPL. Für einen Verkauf ohne Quelloffenlegung bräuchte es eine Lizenz. Alternative mit freier Lizenz: iPlug2, dort ist aber mehr Eigenarbeit nötig, besonders unter Linux.

## 3 Gesamtaufbau

```
┌────────────────────────── Plugin-Hülle (JUCE) ──────────────────────────┐
│  Parameter (APVTS) · Presets · MIDI-Eingang · Zustand speichern/laden   │
│        │                 ▲                                              │
│        ▼                 │ Statuskanal (Tasten, LFO-Phase, Pegel)       │
│  ┌──────────── DSP-Kern (framework-frei, header-only) ─────────────┐    │
│  │ ToneGenerator → Keyboard/Keyer → Busse → Registerfilter/Mixer   │    │
│  │ → Moduswahl → Ensemble(3×BBD) → Ausgangsstufe → Noise/Gate      │    │
│  │ + BassPerc, LFOs, Rausch/Brumm-Quellen                          │    │
│  └─────────────────────────────────────────────────────────────────┘    │
│  GUI-Adapter: deine Vintage-GUI (WebView oder JUCE-Components)          │
└─────────────────────────────────────────────────────────────────────────┘
Offline-Renderer (CLI, gleicher DSP-Kern): MIDI/Notenliste → WAV → Python-Analyse
```

Der **DSP-Kern hängt nicht von JUCE ab**. Dadurch lässt er sich isoliert testen, auf kellerkind2 headless rendern und automatisch gegen Kebus Aufnahmen vermessen.

## 4 DSP-Kern im Einzelnen

Alle Module haben eine `prepare(sampleRate, maxBlock)`- und eine `process(...)`-Methode und halten ihre Parameter in physikalischen Einheiten.

### 4.1 ToneGenerator (Mod. 122-B + MK50240)
- **Taktgeber:** ein Master-Phasenakkumulator bei f₀ ≈ 1,059 MHz, rein rechnerisch, kein Audiosignal. Daraus entstehen die **12 Top-Octave-Phasen über die echten MK50240-Teiler** (239…478), damit die Stimmung exakt den Hardware-Abweichungen von wenigen Hundertstel Cent entspricht.
- **Oktaven:** Jede tiefere Oktave ist die Phase der darüber liegenden ÷2. Damit sind alle Oktaven einer Note phasenstarr wie die Teilerkette, und die Phasen laufen frei durch, auch über Tastenpausen.
- **Parameter:** Grundstimmung (Cent), langsame globale Drift (Betrag, Rate), Pitch-Bend (optional, Hardware hatte keins).
- **Kosten:** Pro Sample werden nur 12 Akkumulatoren fortgeschrieben, die Oktavableitung ist eine Bitverschiebung bzw. Multiplikation.

### 4.2 Keyboard, Hüllkurven, Tastungszellen (Mod. 117, Tastenblöcke)
- **Taste:** Pro Taste (Standard 49, erweiterbar) ein **RC-Hüllkurvenknoten** mit einer echten Einpol-Ladung bzw. -Entladung zur Ziel­spannung. Attack-τ und Release-τ kommen von den Bass/Treble-Reglern, exponentiell gemappt (≈ 3 ms…2,2 s). Eine Diodenschwelle sorgt für das charakteristische „Restglimmen“.
- **Tastungszelle** (pro Taste × Fußlage 4'/8'/16'): Die Kurvenform entsteht analytisch aus der Phase:
  - Entladepuls der Breite w (aus Koppel-C × 22K der Teilerstufe), danach `1 − exp(−t/τ)` mit τ = 47K·C der Zelle.
  - Amplitude = Hüllkurvenspannung × Bauteilwert.
  - **Antialiasing:** polyBLEP/polyBLAMP an den beiden Knicken (Entladekante, Ladebeginn). Kein Oversampling nötig, die Kurvenform ist bekannt.
- **Bauteilwerte pro Zelle:** C, R_out, w und τ kommen aus einer Tabelle nach Schaltplan, dazu optional eine **Streuung** (Toleranz ±5–10 %, fester Zufallssamen pro Instanz = „dein Exemplar“).
- **Leckage:** Nicht gedrückte Tasten liefern einen sehr kleinen Restpegel. Das ist abschaltbar und Teil des Charakter-Reglers.
- **Bus-Routing:** Ob eine Taste auf die **Bass- oder die Treble-Busse** speist, entscheidet der Parameter **Split** (Standard: Bass = untere 24 Tasten, nach links verschiebbar wie gewünscht, auf Wunsch auch nach rechts).
- **Rechenaufwand:** schlimmstenfalls 49 × 3 Zellen. Aktive Zellen laufen in 4er-/8er-SIMD-Blöcken, inaktive (Hüllkurve unter −120 dB) werden übersprungen.

### 4.3 Registerfilter, Zugriegel, Summierer (linke Platine)
- **Registerfilter:** passive CR-Leiter 3. Ordnung für Violin/Viola/Cello Treble und Violin Bass als **Zustandsraum-Modell der echten Leiter** (TPT/bilinear, prewarped). Das 10K-Log-Poti ist das letzte Glied und belastet den Frequenzgang je nach Stellung mit.
- **Zugriegel:** acht Pegel mit Log-Kennlinie wie die 10KA-Potis.
- **Summierer:** vier LM3900-Summierer, je Verstärkung nach Widerständen und **Einpol-Tiefpass 560K‖68p ≈ 4,2 kHz**. Parallel die ungefilterten 100K-Pfade für die Modi.
- **Residual-EQ:** ein fester, sanfter Korrekturfilter, der die gemessene Höhenkurve (−5 dB @ 2,5 kHz … −21 dB @ 9 kHz) genau trifft, soweit Tastungsform und Summierer sie nicht schon liefern. Er wird beim A/B-Vergleich kalibriert.

### 4.4 Moduswahl O / ACC / SOLO / ORCH / ORGAN
Eine Routing-Matrix nach Schaltplan und Messung:

| Modus | Ensemble | Sonstiges |
|---|---|---|
| O | 3 Leitungen, volle Modulation | – |
| ACC | aus (trocken) | ACCORDION-Mischnetzwerk |
| SOLO | 1 Leitung | SOLO-Netzwerk (BC550-Stufe, Mittenanhebung) |
| ORCH | wie O | setzt die Registerregler auf das ORCH-Preset (wie die Hardware-Taste) |
| ORGAN | 3 Leitungen, reduzierte und vorwiegend langsame Modulation | Shunt über R1 |

Die Tasten verhalten sich exklusiv wie am Gerät, die Umschaltung erfolgt klickfrei per Kurz-Crossfade.

### 4.5 Ensemble (Mod. 120 + 121)
- **LFOs:** zwei Sinus-LFOs mit 0,62 Hz und 5,92 Hz, mit **Dreiphasen-Netzwerk** 0°/120°/240°. Die Mischung erzeugt pro Leitung eine Taktmodulation.
- **Pro Leitung (3×):**
  1. Eingangs-Tiefpass 4-polig (2× Sallen-Key nach Schaltplan, ≈ 4,5–6 kHz)
  2. **BBD-Modell:** Verzögerung D(t) = N/(2·f_clk(t)) mit N = 185 (umschaltbar 256) und f_clk um den Mittelwert, sodass D₀ ≈ 2 ms. Die Modulation sitzt im Takt; ±0,71 ms langsam und ±0,31 ms schnell sind gemessen.
     - **Umsetzung:** Ringpuffer in Echtzeit mit hochwertiger fraktionaler Interpolation (kubisch bzw. Allpass). Die Puffergröße richtet sich in ms nach der Samplerate.
     - **Nichtidealitäten:** bandbegrenzendes Halten (Sample & Hold im Takt, optional), Taktdurchgriff (stark gedämpft), **BBD-Rauschen** (Pegel einstellbar), leichte Soft-Saturation.
  3. Ausgangs-Rekonstruktionsfilter nach Schaltplan.
- **Summierung:** wie die Hardware mono. **Optional „Stereo“:** Leitungen auf L/M/R verteilt, als Komfortfunktion klar gekennzeichnet und standardmäßig aus.

### 4.6 BassPerc (Mod. 118)
- **Prioritätslogik:** monophon, die **tiefste gedrückte Taste im Bass-Bereich** setzt sich durch. Der Bereich folgt dem Split-Parameter.
- **Tonquelle:** ÷2-Rechteck aus dem Teilersignal.
- **BASS:** gefiltertes, nasales Puls-/Rechtecksignal.
- **PERC:** tiefpassgefiltertes Rechteck mit **Abklinghüllkurve τ ≈ 390 ms** (gemessen), bei jedem Neuanschlag neu ausgelöst.
- Die beiden Zugriegel R9/R8 regeln die Pegel.

### 4.7 Ausgangsstufe, Rauschen, Gate
- **Ausgangsstufe:** diskrete Gegentaktstufe als sanfte, leicht asymmetrische Sättigung nahe den Rails (2× Oversampling nur hier), Koppel-Hochpass und Ausgangspegel.
- **Rauschen und Brummen**, physikalisch platziert:
  - Tastungsrauschen vor den Registerfiltern
  - BBD-Rauschen in den Leitungen
  - **Brummen 50/60 Hz** mit Harmonischen (gemessen bei 50, 100, 150, 200 Hz)
  - Ein Hauptregler „Charakter“ fasst alles zusammen, dazu Einzelregler im Expertenbereich.
- **Noise-Gate/Expander** (optional, standardmäßig aus): Schwelle, Absenkung, Release. Er bildet nach, was du mit deinem Logan gemacht hast und was vermutlich auch in Kebus Aufnahmen steckt.
- **Expression-Pedal:** Lautstärke wie der EXP-Pedaleingang, gesteuert über MIDI CC11.

### 4.8 Samplerate- und Qualitätsstrategie
- Kern läuft in **Host-Samplerate**. Oszillatoren mit polyBLEP, Filter TPT/prewarped, Verzögerungen in ms. Oversampling nur für die nichtlinearen Stufen.
- **Regressionstest:** Dieselbe Notenfolge wird bei 5 Samplerates gerendert. Spektrum, Modulation und Hüllkurven müssen innerhalb einer Toleranz übereinstimmen (z. B. ±0,5 dB, ±1 Cent RMS).
- **Abgleich gegen Kebu:** Der Offline-Renderer spielt seine Akkorde nach (C4–E4–G4 trocken, C3–E3–G3 in allen Modi usw.). Die Skripte in `analysis/` liefern dieselben Kennzahlen, Zielwerte stehen in `AUDIOANALYSE.md`.
- **CPU-Ziel:** < 5 % eines Kerns bei 48 kHz mit voll gegriffenem Akkord (49 Tasten). Wird im Benchmark-Test gemessen.

## 5 Parameter (vorläufig)

| Gruppe | Parameter | Einheit/Bereich | Hinweis |
|---|---|---|---|
| Bass | Perc, Bass, Cello, Viola, Violin | 0…10 (Log) | Zugriegel |
| Treble | Cello, Viola, Violin | 0…10 (Log) | Zugriegel |
| Hüllkurve | Bass Attack, Bass Sustain, Treble Attack, Treble Sustain | 0…10 | RC-Zeiten exponentiell |
| Modi | O, ACC, SOLO, ORCH, ORGAN | exklusiv | wie Tasten |
| Global | Pitch (±50 Cent), Volume, Expression (CC11) | | |
| Tastatur | Split-Taste, Oktavlage, Tastenzahl (49/61) | | Split verschiebbar |
| Charakter | Charakter gesamt, Rauschen, Brummen (Aus/50/60), Streuung, Drift, Leckage | | „Original“ ↔ „sauber“ |
| Gate | An/Aus, Schwelle, Absenkung, Release | | standardmäßig aus |
| Extras | Stereo-Ensemble, BBD-Stufen (185/256) | | als Nicht-Original gekennzeichnet |

**Presets:** „Hardware-Grundeinstellung“, die fünf Modi als Startpunkte und die 11 Presets der alten Emulation (Werte liegen vor, umgerechnet).

**MIDI:**
- Note On/Off. Die Anschlagdynamik wird wie im Original ignoriert, optional zuschaltbar.
- CC64 Sustain (Komfort), CC11 Expression, Pitch-Bend optional.
- Alle Parameter sind automatisierbar.

## 6 GUI-Schnittstelle

Damit deine Vintage-GUI ohne Umbau des Kerns andockt:
- **Parameterliste als Vertrag:** eine generierte `parameters.json` mit ID, Name, Bereich, Standard, Einheit und Schrittweite. Die GUI spricht nur über diese IDs.
- **Statuskanal (nur lesend, ca. 30–60 Hz):** gedrückte Tasten, Split-Position, LFO-Phasen (für animierte Lämpchen), Ausgangspegel, aktive Modus-Taste.
- **Zwei Wege, je nach deiner Technik:**
  1. **Web-GUI (HTML/CSS/JS):** JUCE 8 `WebBrowserComponent` mit nativer Bridge (`setParameter`, `onParameterChanged`, `onStatus`). Deine Demo lässt sich fast unverändert übernehmen.
  2. **Bitmap/Vektor-GUI:** JUCE-Components mit Filmstrip-Knobs und -Schiebern. Deine Grafiken (z. B. aus `graphics/`) werden zu Sprites.
- **Bis deine GUI fertig ist:** eine schlichte generische Oberfläche zum Testen.
- **Umgesetzt (M5, 2026-10-28):** Variante 1, eigene Bridge statt `parameters.json`; Details in `ui/README.md`.

## 7 Projektstruktur

```
Logan Runs/
├─ CMakeLists.txt
├─ cmake/                    # JUCE via FetchContent/CPM (feste Version)
├─ src/
│  ├─ dsp/                   # framework-freier Kern (header-only)
│  │  ├─ ToneGenerator.h  Keyer.h  Envelope.h  RegisterFilters.h  Mixer.h
│  │  ├─ Modes.h  Ensemble.h  Bbd.h  Lfo.h  BassPerc.h  OutputStage.h  Noise.h  Gate.h
│  │  └─ LoganEngine.h       # verdrahtet alles, Parameter-Struct
│  ├─ plugin/                # JUCE-Hülle: Processor, Parameter, Presets, State
│  └─ gui/                   # Adapter für deine GUI (+ generische Test-GUI)
├─ tools/render/             # CLI: Notenliste/MIDI → WAV (Offline-Abgleich)
├─ tests/                    # Catch2: Samplerate-Invarianz, Filterkurven, Hüllkurven, Echtzeit
├─ analysis/                 # Messskripte + AUDIOANALYSE.md (vorhanden)
├─ reverse_engineering/      # vorhanden
└─ documentation/, audio/, graphics/, original_emulation/  # vorhanden
```

## 8 Vorgehen in Meilensteinen

| # | Inhalt | Ergebnis |
|---|---|---|
| M0 | Git-Repo, CMake-Gerüst, JUCE, CI-Build Windows + kellerkind2, leeres Plugin lädt in der DAW | Grundgerüst |
| M1 | DSP-Kern: Tongenerator, Tastung, Hüllkurven, Register, Summierer + Offline-Renderer + Abgleich „trockener Akkord“ | erster hörbarer Klang, A/B-WAVs |
| M2 | Ensemble (BBD, LFO, Modi), Bass/Perc, Abgleich der Ensemble-Kennzahlen | kompletter Signalweg |
| M3 | Plugin-Hülle mit Parametern, Presets, MIDI, generischer GUI; Samplerate- und CPU-Tests | spielbares VST3 |
| M4 | Charakter (Rauschen, Brummen, Streuung, Drift), Ausgangsstufe, Gate; Feinabstimmung nach Gehör mit dir | „klingt wie meiner“ |
| M5 | Einbindung deiner Vintage-GUI | fertige Oberfläche |
| M6 | Feinschliff, Installer/Paket, Doku | Release |

Jeder Klang-Meilenstein endet mit A/B-Dateien (Original gegen neu) und den Kennzahlen, damit du per Gehör entscheiden kannst.

## 9 Entscheidungen, die bei dir liegen

1. **Framework und Lizenz:** JUCE 8 (Empfehlung). Ist AGPL bzw. Starter-Lizenz für dich in Ordnung, oder soll es kommerziell vertrieben werden?
2. **Plattformen:** Windows sicher. Linux auch (dein kellerkind2 mit DAW-Skripten deutet darauf hin)? macOS?
3. **Formate:** nur VST3 oder zusätzlich CLAP / LV2 / Standalone?
4. **GUI-Technik deiner Demo:** Web (HTML/JS) oder Bitmap/Vektor? Davon hängt Abschnitt 6 ab.
5. **Tastenzahl/Oktavlage:** 49 Tasten wie das Original oder erweiterbar auf 61?

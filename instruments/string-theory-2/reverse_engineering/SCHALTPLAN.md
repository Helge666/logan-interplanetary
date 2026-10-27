# Logan String Melody II – Schaltplananalyse

Quelle: `documentation/logan_stringmelody-ii_sch.pdf` (Logan Electronics, „String Melody 2“, 9.9.1976), Rasterbild 6985×3910 px. Gelesen in Ausschnitten. Werte, die nicht eindeutig lesbar waren, sind mit **(?)** markiert.

Ergänzend herangezogen: [Kebu](https://www.kebu.kouzinbedlam.com/logan_string_melody.html), [till-kopper.de](https://till-kopper.de/logan_string_melody.html), [archive.org-Text zum Schaltplan](https://archive.org/stream/sm_LOGAN_String_Melody_II_schematics/LOGAN_String_Melody_II_schematics_djvu.txt), [Wikipedia](https://en.wikipedia.org/wiki/Logan_String_Melody) und die Reverse-Engineering-Ergebnisse der alten Emulation (`ERGEBNISSE.md`).

## Signalfluss

```
Mod.122-B  LC-Oszillator 1,059 MHz (Varicap BB139, Pitch-Trimmer R21)
   └► MK50240 Top-Octave-Generator: 12 Rechtecke (50 %), ca. C#7…C8 (2217–4186 Hz)
        └► Mod.117  je Note Teilerkette (5 Teiler, für C# 6), jede Oktave → Pulsformer 2N5172
             └► pro Taste 3 Tastungszellen (4'/8'/16'): RC-Sägezahn, Amplitude = Hüllkurvenspannung der Taste
                  └► 6 Busse: TREBLE 4'/8'/16', BASS 4'/8'/16'  (Split fest verdrahtet: Bass = untere 24 Tasten)
                       └► Registerfilter (passive CR-Hochpässe) + Zugriegel-Potis R8…R15 (10K log)
                            └► 4× LM3900-Summierer (−560K/47K, 68 pF → TP 4,2 kHz)
                                 └► Modusschalter SOLO / ORCHESTRA / ACCORDION / ORGAN (+ SOLO-Netzwerk mit BC550)
                                      └► Mod.120  3× TCA350-Eimerkette, Takt-VCOs moduliert von Mod.121 (6 Hz + 0,6 Hz, 0/120/240°)
                                           └► Ausgangsstufe (diskret, BC153/BC414, Gegentakt) → OUTPUT, IMPED-Poti 50K
Mod.118  Bass/Perc: tiefste Basstaste (Prioritätskette) → Pulsformer → SAJ210 (÷2) → BASS (Rechteck) / PERC (Abkling-Hüllkurve)
```

## 1 Tongenerator (Mod. 122-B)

- **Oszillator:** Colpitts/LC mit Spule AF1, 68 pF und 1 nF, Varicap BB139 am Pitch-Trimmer (R21, 1K, über 100K/100n gefiltert). Treiber BC208 → BC250. Laut Plan **f₀ = 1,059 MHz für A = 440 Hz**.
- **Top-Octave-Generator:** MK50240 (Teiler 239…478, 50 % Tastgrad). Laut till-kopper reicht die oberste Oktave von 2215 Hz bis 4185 Hz, also etwa C#7…C8.
- **Pitch-Drift:** Ein LC-Oszillator ist zwar „recht stabil“, driftet aber mit der Temperatur, alle Töne gemeinsam. Als Modell: optional eine sehr langsame globale Tonhöhendrift von wenigen Cent.
- **Stimmung:** Die Teilerverhältnisse sind ganzzahlig, die Stimmung weicht also minimal von der exakt gleichstufigen ab (< ±1 Cent). Das übernehmen wir exakt mit der echten Teilertabelle.

## 2 Teiler und Tastung (Mod. 117) – der eigentliche Klangkern

- **Teiler:** Pro Notenname eine Teilerkette (1st…5th Divider, für C# sechs; laut archive.org-Text HBF4727). Jede Oktave hat einen Pulsformer:
  - Koppelkondensator 470p / 1n / 2n2 / 10n / 47n / 100n (wächst mit der Oktave), Teiler 22K/47K, 2N5172 mit 47K Pull-up auf +15 V.
  - Bei jeder Flanke entsteht so ein kurzer Puls, dessen Breite proportional zur Periode ist.
- **Tastungszelle** (je Taste und Fußlage), Werte am Beispiel A4…A1:
  ```
  Puls-Transistor ──|◄── Diode ──┬── C (nach Masse)
                                 ├── 47K ── Hüllkurvenknoten der Taste (10µ/16V ‖ 220K nach Masse)
                                 └── R_out (330K…680K) ── Fußlagen-Bus
  ```
  - C lädt sich über 47K **exponentiell** auf die Hüllkurvenspannung auf. Der Puls entlädt C über die Diode.
  - Ergebnis: ein **„Haifischflossen“-Sägezahn**, dessen Amplitude der Hüllkurvenspannung folgt. Einen eigenen VCA gibt es nicht.

  | Taste | C 4' / 8' / 16' | τ = 47K·C | R_out | Ladeanteil T/τ (4'/8'/16') |
  |---|---|---|---|---|
  | A4 | 2n2 / 4n7 / 6n8 | 103 / 221 / 320 µs | 330K | 2,8 / 2,6 / 3,5 |
  | A3 | 4n7 / 6n8 / 10n | 221 / 320 / 470 µs | 470K | 2,6 / 3,5 / 4,8 |
  | A2 | 6n8 / 10n / 22n | 320 / 470 / 1034 µs | 560K | 3,5 / 4,8 / 4,4 |
  | A1 | 10n / 22n / 47n | 470 / 1034 / 2209 µs | 680K | 4,8 / 4,4 / 4,1 |

  Bei T/τ ≈ 3…5 ist der Kondensator nach etwa ¼ bis ⅓ der Periode fast voll. Die Kurvenform liegt deshalb zwischen Sägezahn und Puls mit gerundeter Anstiegsflanke. Daher kommt der weiche, „organische“ Grundklang, und die Helligkeit variiert leicht von Taste zu Taste. **Das hat die alte Emulation mit ihren naiven Sägezähnen gar nicht.**
- **Fußlagen und Register:** Treble 4' = Violin, 8' = Viola, 16' = Cello, also drei benachbarte Oktaven. Die Bass-Busse liegen parallel für die unteren Tasten.
- **Tonhöhe:** Die oberste Taste erhält 4' = C8 aus dem Top-Octave-Generator. Daraus folgt: **8' klingt eine Oktave über der MIDI-Taste**, wenn ein 49-Tasten-Controller auf C2…C6 liegt. Das entspricht genau der +12-Verschiebung im alten Plugin (Tasten 36–84 → Töne 48–96).
- **Split:** Er ist nur dadurch festgelegt, ob eine Taste ihre Zellen auf die Treble- oder die Bass-Busse speist. Laut Spezifikation sind es 24 Bass- und 25 Treble-Tasten. In Software ist das ein Routing-Parameter, **der gewünschte verschiebbare Split ist also unkritisch.**
- **Rauschquellen:** Hochohmige Knoten (47K–680K, kleine Kondensatoren), Übersprechen der Puls-Busse auf die Fußlagen-Busse und das Durchsickern nicht gedrückter Tasten (Leckströme der Dioden bei U ≈ 0). Das gibt das typische leise „Orgelrauschen“ und Brummen.

## 3 Hüllkurven (Attack/Sustain, linke Platine, Tastenblöcke)

- **Steuerspannungen:**
  - Attack: Poti R16 (Bass) bzw. R18 (Treble), 10K log an +10 V → 47K → 2N5172 → BC142 → Leitung „BASS/TREBLE ATTACK“ (1K nach Masse).
  - Sustain: R17 bzw. R19, 10K log zwischen +5 V und −5 V → 22K → BC153 → BC143 → „BASS/TREBLE SUSTAIN“.
- **Pro Taste:** Hüllkurvenknoten mit 10 µF ‖ 220K. Der Tastenblock hat drei Kontakte und Bauteile 27K + Diode, 1K + Diode, 15K und 2N5172.
- **Interpretation (noch unsicher):**
  - Bei gedrückter Taste lädt der Knoten von der Attack-Leitung, bei losgelassener entlädt er sich zur Sustain-Leitung.
  - Die Potis verstellen die Spannung, an der sich die RC-Zeiten mit Diodenschwellen abspielen. Das ergibt **exponentielle Verläufe mit einstellbarer Zeit**.
  - Obergrenze für die Release-Zeitkonstante: 220K·10µ = 2,2 s, belastet durch die 47K-Zweige der drei Tastungszellen. Untergrenze: im ms-Bereich (ORGAN-Preset).
- **Kalibrierung:** Die genaue Zeit-Spannungs-Kennlinie leite ich aus den Aufnahmen ab (`Cello_sustain_variations.mp3`, `Cello_viola_violin-attack_variations.mp3`).
- **Gegenüberstellung:** Die alte Emulation rechnet linear mit 100-Hz-Takt. Hier entstehen RC-Exponentialkurven, die wir mit Audiorate rechnen.

## 4 Registerfilter, Zugriegel und Mischer

- **Zugriegel:** acht 10K-log-Potis: R8 Perc, R9 Bass, R10 Cello Bass, R11 Viola Bass, R12 Violin Bass, R13 Cello Treble, R14 Viola Treble, R15 Violin Treble.
- **Passive CR-Hochpässe 3. Ordnung** vor dem Poti (Querwiderstände 100K, 33K, das Poti selbst ist das letzte Glied):

  | Register | Längs-C | Charakter |
  |---|---|---|
  | Violin Treble (R15) | 8n2, 27n, 47n | stärkste Absenkung der Tiefen |
  | Viola Treble (R14) | 15n, 47n, 100n | mittel |
  | Cello Treble (R13) | 33n, 100n, 100n | schwach |
  | Violin Bass (R12) | 33n, 100n, 100n | schwach |
  | Viola/Cello Bass, Bass, Perc | – | ungefiltert (Perc über 100n) |

- **Unsicherheit beim Frequenzgang:** Er hängt stark davon ab, wie hochohmig der Bus speist.
  - Bei Stromspeisung über 330K…680K wirkt der Filter als Tiefensperre: −3 dB bei ~130 / 63 / 51 Hz für Violin / Viola / Cello.
  - Bei Spannungsspeisung wäre es eine breite Höhenanhebung mit 6 dB/Okt. (−3 dB bei ~4,1 / 2,3 / 1,2 kHz).
  - Welche Variante stimmt, entscheiden die Einzelregister-Aufnahmen (`Cello_viola_violin.mp3`). Die Simulation läuft per Knotenanalyse wie oben, inklusive Poti-Stellung und 47K/100n-Last am Schleifer.
- **Mischer:** Vier LM3900 (Norton-Verstärker):
  - Gegenkopplung 560K ‖ 68 pF, Eingänge über 100n + 47K (Poti-Pfade, Verstärkung ≈ 12) oder direkt über 100K (≈ 5,6), Ruhepunkt über 1M an +8 V.
  - Das ergibt **Tiefpass 1. Ordnung bei 1/(2π·560K·68p) ≈ 4,2 kHz** in jedem Summierer. Die alte Emulation hat das als globalen 8-poligen Tiefpass bei 3,95 kHz angenähert, viel zu steil.
  - Ausgänge über 1µ/25 V auf 470K.
  - Es gibt **parallele, ungefilterte Pfade** (100K direkt vom Registereingang) in einen eigenen Summierer. Diesen nutzen die Modi.
- **Modusschalter:**
  - **SOLO** (3-polig): schaltet die Summiererausgänge um und zieht 220K / 150K / 2K2-Netzwerke hinzu. Dazu kommt eine BC550-Stufe mit Doppel-T-Netzwerk (100K / 68n / 2n2, Trimmer R2) und RC-Glättung (100K / 68n). Vermutlich der Vibrato-Oszillator für SOLO; laut Kebu ist SOLO „Vibrato + Mitten-Boost“.
  - **ORCHESTRA:** schaltet den Eingang des vierten Summierers um. Laut Literatur zusätzlich „Preset“-Mischung.
  - **ACCORDION:** schaltet eine 100K/47K-Mischung mit 470K. Laut Kebu der dezenteste Chorus.
  - **ORGAN:** Schalter S4 mit Trimmer R1 (5K) zwischen den LFO-Ausgängen O1 und O2 von Mod. 121, verändert also die Ensemble-Modulation. Laut Kebu klingt es „phaserartig“.
  - Die genaue Wirkung jedes Modus überprüfe ich an den Aufnahmen, bevor ich sie festschreibe.

## 5 Ensemble (Mod. 120 + Mod. 121)

- **Mod. 121 – LFOs:**
  - Zwei RC-Phasenschieber-Oszillatoren (BC207): 6 Hz mit 3× 4µ7 und 0,6 Hz mit 3× 47µ, je ca. 20 Vss, Amplitudentrimmer R23 bzw. R22.
  - Je LFO ein aktives **Dreiphasennetzwerk 0°/120°/240°** (BC207-Stufen, 22K/33K/15K/560/2K2), Mischung über R7 (10K).
  - Literatur: **79 % langsam und 21 % schnell**. Die alte Emulation hat das als 1 : 0,24 abgebildet, ≈ 80/20, also stimmig.
  - Ausgänge M1, M2, M3 gehen an die drei Takt-VCOs.
- **Mod. 120 – drei identische Kanäle:**
  - **Eingang:** 100K + 220n → Pegeltrimmer R4 / R5 / R6 (2K2) → zwei Sallen-Key-Tiefpässe mit BC209:
    - Stufe 1: 1K/22K, 5n6, 470 pF
    - Stufe 2: 1K/22K, 15n, 100 pF
    - Grenzfrequenz (?) ≈ 4,5 kHz bzw. 6 kHz, zusammen 4-polig
  - **Puffer und BBD:** Puffer BC153 → **TCA350** (ITT-Eimerkette, laut Quellen 185 oder 256 Stufen, noch offen) an +8 V.
  - **Takt:** Zweiphasentakt aus einem astabilen Multivibrator (2× BC153, 680 pF, 5K6 / 39K / 10K) mit Diodennetzwerk, frequenzmoduliert über M1…M3.
  - **Ausgang:** 18K / 6n8 / 10K / 22K, dann 680Ω, 100µ, 15n, 3K3 ‖ 100n als Rekonstruktions-Tiefpass → Summierung.
- **Modell:**
  - Delay(t) = N_Stufen / (2·f_clock(t)). Die Modulation sitzt im **Takt**, nicht in der Verzögerung, die Verzögerung ist also proportional zu 1/f.
  - Dazu kommen Anti-Aliasing- und Rekonstruktionsfilter, Clock-Durchgriff, BBD-Rauschen und eine leichte Kompression bzw. Verzerrung der Eimerkette.
  - Der Startwert der Verzögerung kommt aus dem alten Plugin (≈ 1,8–2,7 ms plus Modulation) und wird an `Full_string_ensemble.mp3` nachjustiert.
- **Hauptrauschquelle:** Das BBD-Rauschen und die Taktreste sind der wichtigste Grund für das starke Rauschen, das Kebu beschreibt und du bestätigst. Wir modellieren das physikalisch und mit einstellbarer Stärke.
- **Samplerate:** Alle Zeiten werden in ms, alle Frequenzen in Hz geführt, Puffergrößen hängen von der Samplerate ab. Damit klingt es bei 44,1 / 48 / 96 kHz identisch. Die alte Emulation rechnet in Samples, deshalb klingt sie bei jeder Samplerate anders.

## 6 Bass und Perc (Mod. 118)

- **Prioritätskette:** Pro Basstaste ein Modul (22K, 4K7, 47K, 100K, Dioden, 2N5172) als Kette. Durch kommt jeweils nur die **tiefste gedrückte Basstaste**, der Bass ist also monophon.
- **Signalweg:**
  - Signal über 560K/560K → Pulsformer (3n3, 220K) → zwei 2N5172 → **SAJ210 (÷2)** → Rechteck D1 eine Oktave tiefer.
  - **BASS:** Rechteck über Diode, 22K und 2N5172 mit 47µ/16 V (Gate bzw. Glättung) → 2K2 / 27K → 470n → Ausgang. Laut Kebu „nasaler“ Bass, gut zu einem gefilterten Rechteck passend.
  - **PERC:** Diode → 100n (560Ω / 47K) → Diode → 330K / 10n und 100K mit 10µ/16 V → 2N5172 als VCA mit **perkussiver Abklinghüllkurve** (τ grob 100K·10µ = 1 s). Laut Kebu ein Sub-Bass.
- **Alte Emulation zum Vergleich:** monophoner Sägezahn mit festem 415-Hz-Tiefpass auf nur 12 Tasten. Perc fehlt dort ganz.

## 7 Ausgangsstufe

- **Aufbau:** BC153 als Vorstufe (56K / 39K, 2µ2-Kopplung, Verstärkungstrimmer R3 5K, 25µ + 1K) → Gegentakt BC414/BC153 mit Bootstrap (10/16, 47Ω-Emitterwiderstände) an +A = +18 V → 100µ/25 V → IMPED-Poti R20 50K → OUTPUT. Zusätzlich führt eine 47K/220K-Mischung den Pedaleingang (EXP PEDAL) zu.
- **Modell:** sanfte, leicht asymmetrische Sättigung nahe den Rails statt hartem Clipping, dazu ein Hochpass durch die Koppelkondensatoren.

## Offene Punkte und wie ich sie kläre

> **Stand 27.10.2026:** Registerfilter (Tiefensperre), Hüllkurvenform (RC-exponentiell), Ensemble-Modulation (Tiefen, Frequenzen, kein Trockenanteil) und die Modi sind durch die Audioanalyse geklärt bzw. eingegrenzt, siehe `analysis/AUDIOANALYSE.md`. Offen bleiben die absolute BBD-Verzögerung (perzeptiv unkritisch), die genaue Attack-Kennlinie über den Reglerweg und die ORGAN-Feinabstimmung.

| Punkt | Klärung |
|---|---|
| Speiseimpedanz der Fußlagen-Busse, also ob das Registerfilter als Tiefensperre oder als Höhenanhebung wirkt | Spektren der Einzelregister in `Cello_viola_violin.mp3` |
| Hüllkurvenkennlinie Attack/Sustain | `Cello_sustain_variations.mp3`, `Cello_viola_violin-attack_variations.mp3` |
| TCA350-Stufenzahl, Taktfrequenz, also die absolute Verzögerung | Modulationsanalyse in `Full_string_ensemble.mp3` (Kammfilter-Kerben, Schwebung); Startwert aus dem alten Plugin |
| Wirkung von SOLO / ACC / ORGAN im Detail | Vergleich der Variationen-Aufnahmen |
| Bass / Perc | `Perc_and_bass.mp3` |
| Exakte Teiler- und Pulsbreiten je Oktave | Koppel-C und 22K/47K-Werte sind lesbar; Pulsbreite simulieren |

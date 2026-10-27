# Auswertung von Kebus Aufnahmen

Stand: 27.10.2026.
- **Quelle:** `audio/*.mp3`, alle 44,1 kHz, 192 kbit/s, **mono** (L = R).
- **Werkzeuge:** in diesem Ordner, ausgeführt auf kellerkind2 (numpy/scipy):
  - `overview.py`, `peaks.py`: Übersicht und Spektralspitzen
  - `harmonics.py`, `register_split.py`: Obertonzerlegung, Register-Isolierung
  - `fit_keyer.py`: Modell-Fit der Tastungskurve
  - `envelopes.py`: Hüllkurven
  - `modulation.py`, `ensemble_sim.py`: Messung der Modulation und Simulation des Ensembles

## Inhalt der Aufnahmen

| Datei | Inhalt |
|---|---|
| `Cello_viola_violin` | C-Dur-Akkord C4–E4–G4, dreimal: Cello, Cello + Viola, Cello + Viola + Violin. **Trocken** (Phasen über Sekunden stabil, < 0,5 Cent Schwankung) |
| `Cello_sustain_variations` | Cello-Einzeltöne D5/C6/A#5/A5, zuerst kurz, dann mit langem Ausklang, überlappend |
| `Cello_viola_violin-attack_variations` | zwei gehaltene Töne mit kurzem und langem Attack |
| `Cello_w_ensemble_variations` | Akkord C3–E3–G3 in fünf Varianten, zugeordnet als **O, ACC, SOLO, ORCH, ORGAN** (Reihenfolge der Tasten, passt zu allen Messwerten) |
| `Full_string_ensemble` | Akkordfolge um D, voller Satz, zweimal (laut Kebu einmal ohne EQ und einmal mit +5 dB bei 6 kHz) |
| `Perc_and_bass` | erst PERC-Töne (0,6–7,9 s), dann BASS-Töne (9,1–16,2 s) |

## Tonhöhe und Fußlagen
- **Stimmung:** +0,5…+1 Cent über A = 440 Hz, keine messbare Drift über die Aufnahmedauer.
- **Fußlagen bestätigt:** Cello = Tastenton, Viola = +1 Oktave, Violin = +2 Oktaven. Für unser MIDI-Mapping bedeutet das: Cello klingt auf der gespielten MIDI-Note.
  Das alte Plugin legt dagegen den 8'-Ton auf Taste + 12. Welche Oktavlage Kebus Tastatur hatte, lässt sich aus den Aufnahmen nicht ablesen. Ich lege es als Parameter „Oktavlage“ an.

## Registerfilter und Klangspektrum (Frage 1: geklärt)
- **Frequenzgang:**
  - Alle drei Register liegen spektral nahe an einem **Sägezahn** (−6 dB pro Verdopplung der Obertonnummer), mit tonabhängigen Kerben und Welligkeiten.
  - **Keine breite Höhenanhebung.** Die passiven CR-Netzwerke wirken nur als Tiefensperre, wie bei Speisung über die hochohmigen Tastungswiderstände (330K…680K) zu erwarten. Grenzfrequenzen nach Schaltplan: ~130 / 63 / 51 Hz (Violin / Viola / Cello Diskant).
- **Hochtonabfall** des trockenen Gesamtsignals gegenüber einem idealen Sägezahn (Median über 3 Töne):

  | Frequenz | 1,5 kHz | 2,5 kHz | 3,5 kHz | 4,5 kHz | 5,5 kHz | 7 kHz | 9 kHz | 11 kHz |
  |---|---|---|---|---|---|---|---|---|
  | Abfall | −2 dB | −5 dB | −7 dB | −10 dB | −14 dB | −17 dB | −21 dB | −25 dB |

  Das ist ein sanfter Abfall von etwa 9 dB pro Oktave, kein steiler Filter. Er entsteht aus drei Anteilen:
  - der Tastungskurve (abgerundete RC-Flanken),
  - dem LM3900-Tiefpass bei 4,2 kHz,
  - der Ausgangsstufe.

  Zum Vergleich: Das alte Plugin hat einen 8-poligen Tiefpass bei 3,95 kHz, also −48 dB/Okt. **Das ist ein Hauptgrund für den Klangunterschied.**
- **Helligkeit pro Ton:** Sie streut deutlich. E4 hat noch bei 6 kHz kräftige Obertöne, C4 und G4 fallen früher ab und haben **Spektralkerben** (C4 um den 13., G4 um den 8. Oberton). Das ist die Signatur der Entladepause der Tastungsstufe (Pulsbreite ≈ 300 µs bei C4/G4, deutlich kürzer bei E4).
  - Das ist echter Hardware-Charakter und kommt ins Modell, mit Pulsbreite und RC-Zeitkonstante pro Teilerstufe.
  - Ein freier Fit pro Ton ist mit nur drei Tönen nicht eindeutig. Die Werte leite ich aus dem Schaltplan ab (Koppel-C pro Teilerstufe, 47K·C) und gleiche sie per A/B-Vergleich ab.

## Hüllkurven (Frage 2: geklärt)
- **Form:** Attack und Release sind **exponentiell (RC)**. Der Release ist eine Gerade in dB: Fit-Fehler 0,7–1,1 dB exponentiell gegenüber ~40 dB bei linearer Annahme.
- **Attack:** Ein langer Attack folgt der RC-Ladekurve (t₅₀ liegt bei 0,26 der 10–90-%-Spanne, ideal 0,27). Gemessen wurden 10–90 % = 741 ms, also τ ≈ 340 ms.
- **Kurzer Attack:** 10–90 % = 50–120 ms bei den Sustain-Variationen (τ ≈ 25–50 ms), im ORGAN-Fall nahezu sofort.
- **Release:** von τ ≈ 5 ms (Sustain-Regler zu, praktisch sofort aus) bis τ ≈ 325–420 ms (−21…−27 dB/s) in den Aufnahmen. Laut Schaltplan reicht der Bereich bis τ ≈ 2,2 s.
- **Polyphonie:** Jede Taste hat ihre eigene Hüllkurve (überlappende Töne addieren sich). Einen gemeinsamen Hüllkurvenbus gibt es nicht.
- **Folgerung:** Das alte Plugin rechnet linear im 100-Hz-Takt, das ist hörbar falsch. Neu: RC-Hüllkurve pro Taste in Audiorate. Die Regler bilden exponentiell auf τ ab, etwa 3 ms…2,2 s.

## Ensemble (Frage 3: geklärt)
Gemessen wurde die Tonhöhenmodulation einzelner Teiltöne (Momentanfrequenz). Zum Abgleich habe ich das Dreileitungs-Modell additiv simuliert und mit derselben Messung ausgewertet.

- **LFOs:** **5,92 Hz** und **0,62 Hz**, Sinus.
- **SOLO = eine Leitung**, reines Vibrato, auf allen Teiltönen gleich: ±20 Cent bei 5,92 Hz und ±4,8 Cent bei 0,62 Hz. Umgerechnet:
  - **Verzögerungsmodulation ±0,31 ms (schnell) und ±0,71 ms (langsam).**
  - Verhältnis in der Verzögerung ≈ 70 : 30. Die Literatur nennt 79 : 21 als LFO-Mischung; die Differenz ist plausibel durch den 1/f-Zusammenhang zwischen Takt und Verzögerung und durch die Phasenschieber.
  - Gegenprobe mit Simulation (eine Leitung): 14 Cent RMS, gemessen 14–16 Cent.
- **O = drei Leitungen, 0°/120°/240°, gleiche Tiefe wie SOLO, ohne Trockenanteil.** Tonhöhenschwankung in Cent RMS:

  | Teilton | 131 Hz | 262 Hz | 523 Hz | 1046 Hz | 2093 Hz |
  |---|---|---|---|---|---|
  | gemessen | 1,3 | 6,1 | 27,3 | 16,0 | 7,9 |
  | Modell | 0,8 | 5,6 | 27,0 | 14,2 | 9,2 |

  Mit 50 % Trockenanteil passt es schlechter (262 Hz: 8,7 statt 6,1 Cent).
- **ORCH:** Modulation wie O. Zusätzlich setzt die Taste eine Registermischung (im Segment wird Viola hörbar zugeschaltet).
- **ACC:** **praktisch trocken** (< 1,3 Cent Schwankung). Das alte Plugin hat bei „ACCORDIAN“ ebenfalls kein Ensemble.
- **ORGAN:** drei Leitungen mit **reduzierter, überwiegend langsamer** Modulation, am besten passend ≈ ±0,5 ms langsam und ±0,06–0,1 ms schnell. Der Fit ist gröber (Fehlerfaktor ≈ 1,7), der Wert ist ein Startpunkt zum Abhören.
- **Grundverzögerung D0:** Sie lässt sich aus den Aufnahmen nicht bestimmen. Ohne Trockenanteil wirken nur die Verzögerungsdifferenzen zwischen den Leitungen.
  Physikalisch begrenzt: D0 muss größer als die Modulation sein (> ~1,1 ms). Mit TCA350 (185 oder 256 Stufen) und plausiblem Takt passen 1,5–3 ms. Startwert 2 ms, ohne hörbare Auswirkung außer der Latenz und der Filterlage der Eimerkette.

## Bass und Perc
- **PERC:** tiefpassgefiltertes Rechteck (ungerade Obertöne dominieren: h3 −20 dB, h5 −38 dB, gerade ≤ −25 dB). Exponentielles Abklingen mit **τ ≈ 375–400 ms** (−22 dB/s), bei Neuanschlag neu ausgelöst.
- **BASS:** gehaltener Ton, deutlich heller und „nasal“ mit kräftigen geraden Obertönen (h2 −15 dB, Obertöne bis h20 bei −40 dB). Er klingt eher nach dem Puls bzw. der Tastungskurve des Bass-Busses als nach reinem Rechteck.

## Rauschen und Brummen
- **Trocken:** Rauschabstand ≈ 45 dB.
  - **50-Hz-Netzbrummen** mit Harmonischen bei 100, 150 und 200 Hz (≈ −87 dB/Hz relativ).
  - Rauschen nach oben leicht fallend.
- **Mit Ensemble:** Rauschabstand ≈ 40 dB. Zusätzlich breitbandiges Rauschen bis ~8 kHz mit Schwerpunkt 1–6 kHz (Eimerketten), oberhalb ~10 kHz steiler Abfall durch den Rekonstruktionsfilter.
- **Nachklingen:** In den Pausen bleiben die Akkordtöne bei −45…−50 dB unter dem Nutzsignal hörbar. Das passt zu den RC-Hüllkurven mit langem Ausklang bzw. zu Leckströmen der Tastung.
- Das deckt sich mit deiner und Kebus Erfahrung: viel Rauschen, das Nutzsignal liegt aber klar darüber.
- **Vermutlich Noise-Gate bzw. Expander in den Aufnahmen:**
  - Am Notenende fällt der Pegel bei etwa −50 dBFS in 5 ms sprunghaft um ~16 dB (z. B. `Cello_sustain_variations` bei 1,11 s und 4,65 s). Das ist schneller als selbst die kürzeste gemessene Release-Kurve.
  - Die Pausen sind trotzdem nicht stumm (−62…−70 dBFS). Es wäre also eher ein Gate mit begrenztem Absenkbereich oder ein Expander.
  - Dateianfang und -ende sind digital still, das kommt vom Schnitt.
  - Folge: Die gemessenen Pausenwerte sind eine **Untergrenze**. Das Rauschen während des Spielens dürfte bis zu ~15 dB höher liegen, der echte Rauschabstand also eher bei 25–35 dB.
  - Die Release-Fits sind davon nicht betroffen, sie wurden nur oberhalb Rauschboden + 6 dB ausgewertet.
- **Für das Plugin:** Rauschstärke einstellbar, dazu ein **optionales eingebautes Noise-Gate/Expander** (Schwelle, Absenkung, Release), so wie du es mit deinem Logan gemacht hast. Es liegt hinter der Rauscherzeugung und ist standardmäßig aus.

## Konsequenzen für die Neuentwicklung

| Bereich | alte Emulation | neu (gemessen bzw. aus dem Schaltplan) |
|---|---|---|
| Wellenform | naiver Sägezahn | RC-Tastungskurve mit Entladepuls, bandbegrenzt, Helligkeit pro Teilerstufe |
| Höhen | 8-poliger TP bei 3,95 kHz | sanfter Abfall ≈ 9 dB/Okt (Tabelle oben) |
| Registerfilter | – | CR-Tiefensperren 3. Ordnung (~50–130 Hz) |
| Hüllkurve | linear, 100-Hz-Takt | RC-exponentiell, Audiorate, pro Taste |
| Ensemble | 3 Delays in **Samples** | 3 Leitungen in **ms**: 0,62 Hz ±0,71 ms + 5,92 Hz ±0,31 ms, 0/120/240°, Eimerketten-Filter + Rauschen |
| Modi | 3 Zustände | O, ACC (trocken), SOLO (1 Leitung), ORCH (O + Registermischung), ORGAN (reduzierte Modulation) |
| Perc | fehlt | Rechteck-TP mit τ ≈ 390 ms |
| Rauschen/Brummen | – | einstellbar: 50-Hz-Brummen, Tastungs- und Eimerkettenrauschen |

## Weiterhin offen
- Exakte Attack-Kennlinie über den ganzen Reglerweg. Aus den Aufnahmen kennen wir nur einzelne Punkte, die Reglerstellungen sind unbekannt.
- Pulsbreite und τ für jede Teilerstufe einzeln (aus dem Schaltplan ableiten, dann nach Gehör feinjustieren).
- ORGAN-Modulation genauer: nach dem ersten Prototyp per A/B-Vergleich abgleichen.
- Absolute Oktavlage relativ zu MIDI: als Parameter, Standard nach deinem Gerät.

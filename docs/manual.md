# TECHNOBOX – Bedienungsanleitung (0.4.0)

TECHNOBOX ist eine Berlin-Techno-Groovebox für das M-VAVE FM-1: eine Kick, aus der die **Rumble Machine** ihre
Fahne formt, sechs Machine-Spuren (Percussion, Bass, Synth), ein sample-genauer Step-Sequencer und eine
Punch-in-Bank für den Live-Einsatz. Dieselbe Engine läuft im Browser-Emulator.

## Grundbegriffe

- **Kick-Machines:** 909 PUNCH, WAREHOUSE, IND HAMMER, HARD TAIL. Alle haben PITCH, PUNCH, DECAY, DRIVE; dazu je
  vier eigene Regler (909: CLICK, SWEEP, SWP T, CLK TONE · WAREHOUSE: SWEEP (zweite Stufe), DEPTH, GLIDE, CLICK ·
  HAMMER: METAL, RATIO, HIT, CLICK · HARD TAIL: TAIL DRV, ATTACK, SWEEP, TONE).
- **Rumble:** Die Kick ist die Quelle. Abgriff FULL/BODY/TAIL, PRE oder POST Kick-Drive, parallel vor
  Dry-Level und Dry-Mute: Eine stumme Dry-Kick speist den Rumble weiter. Dazu **Ghost-Hits**: Jeder Trig der
  RUMBLE-Spur (und jede Taste, die auf ihr gespielt wird) schlägt die Kick-Machine noch einmal an, aber nur in den
  Rumble, ohne trockenen Schlag und ohne die Kick abzuschneiden. Die Tonhöhe kommt aus der Note des Steps (C2 =
  Tonhöhe der Kick, C3 eine Oktave höher), der Pegel aus **GHOST** (pro Step lockbar; 0 = aus). So entsteht der
  „MIDI-Rumble“ der Tutorials: Offbeat- oder Sechzehntel-Fahnen und Rumble-Basslinien aus der Kick selbst.
  Kette: Send (+ Ghost) → IN-Drive (PRE DRV) → Hall/Delay (6 Routings, nur nass) → HP → RET-Drive (**GRIT**) →
  **TONE** (24-dB-Tiefpass mit **RESO**) → Post-LP → Volume Shaper → Return-Level/Mute. Der Hall ist oberhalb von
  ~150 Hz stereo (WIDTH), darunter mono (Sub bleibt im Club zentriert). Das Delay
  reicht bis 1 s: D TIME über den ganzen Regelweg, D SYNC 1/2 bis hinunter zu 120 BPM (darunter die halbe Länge).
  Die drei Drive-Stufen werden ab ca. 18 dB nicht mehr leiser nachgeregelt: mehr Drive = mehr Zerrung bei etwa
  gleichem Pegel.
- **Send Cut** schließt die Einspeisung, die Fahne klingt aus. **Return Mute** schneidet den Rückweg.
  **Freeze** hält die Hall-Fahne (in den Delay-Routings auch die Delay-Schleife) bei geschlossener Einspeisung;
  Filter und Shaper bleiben bedienbar; beim Lösen kommt die Einspeisung zurück und die Fahne klingt normal ab.
  Die **Stummschaltung der RUMBLE-Spur** (ARP-Ebene, Taste 2, mit MUTE Q) schaltet den Rumble-Return stumm.
- **Volume Shaper:** zwei Kurven A/B mit bis zu 8 Punkten (Linear, Smooth, Hold). Ducking ist das Preset DUCK.
  Modus KICK (startet am tatsächlichen Kick-Anschlag inkl. Microtiming; Ratchets: EVERY oder FIRST), CLOCK (läuft
  synchron über Beat/Takt/2 Takte, auch durch Kick-Pausen), STEP (die Trigs der RUMBLE-Spur starten die Kurve).
  Nach Kurvenende bleibt der letzte Pegel. DEPTH skaliert, SHIFT verschiebt; mit SPLIT > 0 gilt HI DEPTH oberhalb
  der Trennfrequenz (Sub taucht ab, raue Textur bleibt). **L SYNC** setzt die Kurvenlänge in Notenwerten (1/32 …
  1/2) statt LENGTH in ms: Das Ducking bleibt bei jedem Tempo gleich lang im Verhältnis zum Beat.
- **Spuren:** 1 KICK · 2 RUMBLE (Ghost-Hits, Trigger-Spur des Shapers) · 3–8 Machine-Spuren. Auf 3–8 ist jede Machine
  wählbar:
  - Percussion: RIM (TUNE, SPREAD, DAMP; Accent verlängert die Resonanz), SCRAPE (FREQ, SWEEP, DIRECT,
    HIT, FRICTION, Q, RATE; Accent öffnet den Bandpass), SKIN (PITCH, TENSION, STRIKE, DECAY, NOISE, BEND; Accent
    verschiebt den Anschlag), WIRE (LENGTH = Tonhöhe, DAMP = Schärfe, BURST, TONE, DECAY; Accent: längerer,
    hellerer Impuls), BURST (COUNT 2–4, SPACING, FREQ, Q, ENV, DECAY, TAIL; Accent: ein Impuls mehr, heller),
    NOISE HATS (COLOR, TONE, CLOSED, OPEN, RING; **Note 46 = offen**, sonst geschlossen; eine Spur = gemeinsamer
    Choke; Accent länger/lauter), RIDE (ein Ride-Becken nach dem 808-Cymbal: sechs Rechteck-Oszillatoren durch zwei Bänder, das tiefe „Wash“ klingt
    lang, das hohe Zischen kürzer; dazu eine Glocke aus drei Stab-Moden und der Stockanschlag; PITCH, BELL, DECAY,
    TONE, SPREAD, STICK, LO-FI (das 6-Bit-ROM der 909: Rate und Bits runter), DRIVE; Accent heller, länger, mehr Glocke;
    ersetzt TEXTURE – alte Projekte laden dort RIDE),
    SNARE (nach der 909: zwei geformte Sinus um 180/330 Hz mit eigenen Abklingzeiten, Rauschen in einen „snappy“
    Hochpass- und einen Körper-Pfad geteilt; TUNE, SPREAD, BODY, SNAPPY, SNAP DEC, TONE, BEND, DRIVE – für Techno
    tiefer gestimmt und gefahren), METAL (Industrial-FM-Schlag: Träger, Modulator mit kurzem HIT, ein zweiter weit
    oben als RING; PITCH, RATIO, INDEX, HIT, DECAY, RING, TONE, DRIVE), **MODAL** (ein angeschlagener Stab: vier
    Moden, MATERIAL von Holz (Marimba-Stimmung 1 : 4 : 10 : 17, die hohen Moden sterben schnell) bis Metall
    (1 : 2,3 : 4,3 : 6,6, lang und hell); PITCH, MATERIAL, DECAY, STRIKE (Schlägel weich und dunkel bis hart und
    hell), POSITION (wo der Stab getroffen wird: welche Moden klingen), SPREAD (Moden verstimmt), NOISE, DRIVE;
    Accent härter), **COWBELL** (nach der 808: zwei Rechteckwellen, 540 und 800 Hz, durch einen Bandpass, ein kurzer
    Schlag auf einem längeren Klingen; PITCH, RATIO, DECAY, TONE, HIT, Q, LO-FI, DRIVE).
  - Bass/Synth (spielen die Step-Note + TUNE): IMPULSE BS (BALANCE, RATIO, HOLLOW), RES PAIR (BEND, DAMP, MOVE),
    FILT VOICE (durchlaufender Oszillator, zwei Bandpässe pro Step, SPREAD, Gate = Step-Gate), FB STAB (zwei
    gekoppelte Delay-Leitungen, COUPLING, INTERVAL), PULSE BASS (WIDTH, CUTOFF, ENV), FM BASS (RATIO, INDEX, BITE),
    RES BASS (DAMP, TONE, SUB, PUNCH), CHORD STAB (VOICING: Quinte, sus2, Moll ohne Grundton, sus4, m9 ohne
    Grundton), FM HOOK (RATIO, DETUNE, INDEX, IDX DEC, FEEDBK: Glocke bis Stahlplatte), SYNC LEAD (SWEEP, SWP DEC,
    RATIO), RES DRONE (zwei driftende schmale Bandpässe, SPREAD, ATTACK/RELEASE am Gate). GLIDE = Slide-Zeit.
  - Werks-Presets: die Grundwerte jeder Machine. **Slide** auf einem Step zieht die Tonhöhe zur nächsten Note,
    die Hüllkurve läuft weiter.
- **FX-Delay:** Send der Spuren 3–8 (FX SEND), dunkel (Tiefpass im Feedback), Feedback weich begrenzt, synchron
  oder in ms.
- **Accent als Modulationsquelle:** drei Ziele (LEVEL, SEND, P1–P8) mit eigenem Betrag (ACCENT-Seite).
- **Locks:** bis zu 4 Parameter pro Step. Ein Lock gilt ab seinem Trig bis zum nächsten Trig derselben Spur.
  Locks der RUMBLE-Spur haben für Rumble-Parameter Vorrang vor Locks der Kick-Spur.
- **Step:** Trig, Accent, Microtiming (±50 % eines Steps), Ratchets 1–8, Bedingung (immer, FILL, nicht FILL,
  k-ter von n Durchläufen). Spurlänge 1–64, Reset nach N Takten (0 = frei laufend; so läuft 15 gegen 16).
- **Quantisierung:** Mutes sofort / nächster Beat / nächste Eins; Shape-A/B-Wechsel nach AB QUANT; ein geladenes
  Projekt übernimmt bei laufendem Sequencer auf der nächsten Eins. Laufende Fahnen werden nie hart zurückgesetzt.

## Neu in 0.4.0 (2026-12-06)

- **Szenen.** Vier Szenen pro Projekt halten den Klang ohne die Steps: alle globalen Werte (Rumble, Shaper, FX,
  Master, Accent) und die Spur-Parameter des laufenden Patterns. **GLO halten:** weiße 9–12 rufen Szene 1–4 ab
  (wann: RECALL Q; die wartende blinkt, SEL + HOME nimmt den Abruf zurück), **SEL + weiße 9–12** speichert den Klang
  jetzt in die Szene. Tempo, Master, Mutes und die Live-Einstellungen bleiben beim Abruf. Hat eine Spur inzwischen
  eine andere Machine, bleiben deren eigene Parameter; Pegel, Pan, Send und Spur-Effekte kommen zurück. Die Szenen
  werden mit dem Projekt gespeichert (Zeilen `scene`, `sg`, `sp`, `sm`, nur wo sie abweichen).
- **MORPH TO** (K3 in der MUTE-Ebene, LIVE-Seite): wohin MORPH gleitet – SNAP (der Snapshot, wie bisher) oder
  SCENE 1–4. So morpht man zwischen zwei Szenen: Szene 1 abrufen, MORPH TO SCENE 2, mit K2 MORPH hinübergleiten.
  K4 in der MUTE-Ebene ist RECALL Q.
- **Rumble-Presets.** Auf den Seiten RUMBLE und SPACE wählt **PRESET** einen Charakter, **OCT+ lädt** ihn, OCT−
  behält den alten (SEL + HOME nimmt das Laden zurück): **DARK HALL** (langer dunkler Hall, TONE 180 Hz),
  **WAREHOUSE** (kürzerer Raum, mehr Grit, offener), **DUB** (Hall und punktierte Echos nebeneinander),
  **GRIND** (dichte Platte, gefaltet und hart geclippt, dann tief zu), **ROLLER** (Hall mit Echos in drei Bändern),
  **TIGHT** (kleiner Raum, kurz und pumpend). Ein Preset setzt Route, Hall, Ton, Drives, Breite und Ducking;
  Pegel, Send, Tap und Mutes bleiben.
- **ROUTE REV+MB (Mehrband-Rumble, nach Bonedo):** Der Hall plus seine Echos in drei Bändern mit eigener Zeit:
  tief (unter ~110 Hz) im Delay-Takt, Mitte (~220 Hz) in einem Drittel, hoch (über ~450 Hz) in der Hälfte – bei
  SYNC 1/8 also 1/8, 1/16-Triole, 1/16. Die Fahne rollt mit eigenem Groove. FEEDBK, FB LP und der FB-Drive gelten
  auch hier; auch bei FEEDBK 0,98 und FREEZE bleibt die Schleife stabil.
- **Hall-Charakter** (SPACE, dritte Reihe): **CHARACTR** ROOM (kurze Leitungen, dunklere Wände), PLATE (sofort
  dicht, hell, lebhafter), HALL (der Hall aus 0.3). DECAY gilt in allen dreien. **PRE SYNC** setzt das Pre-Delay in
  Notenwerten (1/64 … 1/16; OFF: PREDLY in ms) – der Hall setzt im Groove ein; zu lang für die Leitung (1/16 unter
  75 BPM) halbiert es sich, bleibt im Takt. Dazu PREDLY und DAMP auf derselben Reihe.
- **Zwei neue Percussion-Machines:** MODAL (Holz bis Metall) und COWBELL (siehe Grundbegriffe). In der
  MACHINE-Ebene (EDIT halten) liegen sie auf **schwarz 7 und 8**.
- **Neues Kit „Roller“** (Browser, `kits/05-roller.tbx`): ROLLER-Rumble, MODAL in 12 gegen 16, COWBELL in 10 gegen
  16, eine dunklere Szene 1 und MORPH TO SCENE 1.

### Rumble nach den Tutorials, MUTE-Ebene

- **Kette wie in den Rumble-Tutorials** (Attack Magazine, MusicRadar, Bonedo, Computer Music): Hall → **GRIT**
  (Verzerrung) → **TONE** als steiler 24-dB-Tiefpass → Ducking. Vorher kam die Verzerrung nach dem Filter, ihre
  Obertöne blieben ungefiltert. Jetzt darf GRIT kräftig zupacken: Die Fahne wird dichter und knurrt, das Filter nimmt
  das Kratzen weg. GRIT hat 9 dB Vorlauf (der Hall ist leise, vorher sättigte die Stufe kaum) und hält die
  Lautstärke: von 0 bis 30 dB höchstens ein paar dB Unterschied statt vorher 6 dB lauter.
- **TONE** wie in den Tutorials setzen: 100–250 Hz für das dunkle Grollen, um 800 Hz offener.
- **WIDTH** (SPACE): Der Hall wird oberhalb von ~150 Hz stereo, darunter bleibt er mono (24 dB steil getrennt; unter
  120 Hz liegt die Seite 20 dB unter der Mitte) – breit im Raum, im Club kompatibel.
- **ROUTE REV+DLY:** Hall und Delay nebeneinander statt hintereinander (wie das Effekt-Rack bei MusicRadar).
- **RUMBLE-Seite:** SEND, DECAY, TONE, LEVEL / DUCK, LENGTH, **GRIT**, SIZE. **SPACE:** ROUTE, SYNC, FEEDBK,
  **WIDTH** / HP, RESO, GHOST, **PRE DRV** (Crunch auf die Kick vor dem Hall).
- **GLO halten: MUTE-Ebene.** Weiße oder schwarze Tasten 1–8 schalten die Spuren stumm (wann: MUTE Q, K1),
  SEL + Taste Solo, weiße 16 holt alle zurück. GLO antippen öffnet weiter die GLOBAL-Seite.

## Neu in 0.3.0 (2026-12-06)

- **16 Patterns pro Projekt.** Jedes Pattern hat eigene Steps, Locks, Machines, Klänge und Spurlängen.
  **ARP halten** öffnet die PATTERN-Ebene: weiße Tasten 1–16 wechseln das Pattern (wann: PAT Q, sofort, auf dem
  Beat oder der Eins; das wartende blinkt), **SEL + weiße Taste** kopiert das laufende Pattern dorthin, **REC**
  leert das laufende Pattern (Klänge und Längen bleiben; SEL + HOME holt es zurück), schwarze Tasten 1–8 schalten
  die Spuren stumm (SEL: Solo), **OCT−** Recall, **SEL + OCT+** Snapshot speichern; K1 MORPH, K2 PAT Q, K3 MUTE Q,
  K4 SWING. Bilder mit Inhalt leuchten gedimmt, das laufende hell. Den SONG-Modus gibt es nicht mehr; die
  ARP-Seite heißt LIVE (Quantisierungen, Fill, Makro; PRESET blättert dort durch die Patterns).
- **Spurlänge schnell:** **SEQ halten + weiße Taste** – die Spur endet auf diesem Step (1–16); SEQ + OCT+/OCT−
  wählt die Steps 17–32, 33–48, 49–64. Jede Spur hat ihre eigene Länge (1–64): eine Spur auf 16, eine auf 15, eine
  auf 7 – Polyrhythmus. Weiter auch auf der SEQ-Seite mit K1 LENGTH.
- **Rumble auf zwei Seiten.** ENV: **RUMBLE** (SEND, DECAY, TONE, LEVEL / DUCK, LENGTH, DRIVE, SIZE) und **SPACE**
  (ROUTE, SYNC, FEEDBK, PREDLY / HP, RESO, GHOST, GRIT). Die übrigen Werte (Tap, Drive-Arten und Trims, Damp,
  freie Delay-Zeit, Post-LP) stehen im Projekt und in der Studio-Ansicht unter EXPERT. DRIVE und GRIT schalten
  ihre Stufe ein, wenn sie aus ist.
- **Hall ohne Metall.** Der Rumble-Hall hat jetzt acht statt vier Leitungen, vier Diffusoren am Eingang und zwei
  langsam schwankende Leitungen. Gemessen am Impuls: die Kammfilter-Welligkeit im Spektrum sinkt von 12–16 dB auf
  7–9 dB, die Echodichte ist fast die von Rauschen (vorher klar einzelne Reflexionen). DECAY und Lautstärke bleiben
  wie vorher.
- **Hilfe im Popup:** Wer einen Regler dreht, sieht über Name und Wert eine Zeile, was er tut.
- **Speicher:** Das Projekt liegt in bis zu 16 Flash-Objekten (61 KB Text); Patterns ohne Inhalt werden nicht
  geschrieben. Ein Projekt hält bis zu 1024 Locks (höchstens 4 pro Step).

## Klang: Grundsätze (Audit 2026-11-27)

- **Gleich laut:** Jede Machine ist auf die Lautheit ihrer Art eingemessen (Percussion, Bass, Synth). Ein
  Machine-Wechsel springt nicht mehr um bis zu 38 dB; die Kits behalten ihre Mischung.
- **Accent** macht jede Machine hörbar lauter (+2,5 dB) und verändert zusätzlich ihren Klang (Filter, Biss,
  Anschlag). PULSE BASS hat 303-Art: Accent verkürzt die Filterhüllkurve, mehrere Accents hintereinander drehen
  das Filter immer weiter auf (Accent-Sweep), das Filter ist 24 dB steil mit kräftiger Resonanz.
- **DRIVE** blendet auf den ersten 15 % weich ein (kein Pegelsprung beim Verlassen von 0). Filter und Q halten bei
  FILT VOICE und SCRAPE den Pegel (vorher bis 19 dB Unterschied über den Regelweg).
- **NOISE HATS** nach der 808: sechs Rechteck-Oszillatoren (205,3 … 800 Hz) durch Bandpässe bei 3,44 und 7,1 kHz,
  gegen Rauschen, das früher ausklingt; COLOR mischt Metall und Rauschen. **BURST** startet als 909-Clap (≈1,15 kHz,
  Q 1,9, 11 ms Abstand).
- **FB STAB** schaukelt sich nicht mehr auf (die Sättigung in der Schleife verstärkt nie), DECAY regelt die
  Fahne; EXCITE verlängert den Anstoß, statt lauter zu machen.
- **LIFE** (GLOBAL): jeder Anschlag der Spuren 3–8 ein wenig anders (Pegel bis ≈ −2 dB, Stimmung ein paar Cent);
  die Kick bleibt immer gleich. **SWING** (SEQ, GLOBAL) verschiebt die Off-Sechzehntel (50 % gerade, 54 % leichter
  Schub, 66 % Triole).
- **Tonhöhe ohne Pegelsprung:** IMPULSE, FILT VOICE, RES BASS und RES DRONE gleichen hohe und tiefe Noten aus
  (vorher bis 13 dB Unterschied über ±2 Oktaven): Basslinien bleiben gleichmäßig.
- **Mehr Wirkung, wo vorher wenig war:** SKIN TENSION (von lockerem Fell zu straffem Metall), HATS RING, RES BASS
  SUB. SCRAPE FREQ hält den Pegel.
- **FX HP** (FX-Delay): ein Hochpass im Feedback – jede Wiederholung dünner, die Dub-Fahne matscht nie.
- **Trig-Bedingung Zufall** 75 / 50 / 25 % (GRID: Step halten + ALGO; Datei: `c=p50`): jeder Durchgang neu
  gewürfelt, aber wiederholbar.
- Bereiche, wo vorher Leerlauf war: HARD-TAIL-TONE 60 Hz–1,9 kHz (dort liegen die Obertöne der Fahne), IMPULSE
  FILTER 60 Hz–3 kHz, RES PAIR FILTER 80 Hz–4 kHz als Formant, RIM TONE bis 2 kHz, FM-FEEDBK bis 0,48 (darüber war
  nur Rauschen), Rumble-TONE 80 Hz–6 kHz. SCRAPE DIRECT
  blendet stufenlos von fallend über stehend zu steigend.

## Punch-in-Bank (live)

| | Wirkung | Ziel (PUNCH-Seite) | Quantisierung |
|---|---|---|---|
| 1 CUT | schließt den Rumble-Return; beim Loslassen kommt die laufende Fahne in 25 ms zurück | Rumble | sofort |
| 2 SLICE | alternative Shaper-Kurve über einen Beat: kurzer Puls auf der 2., längerer auf der 4. Sechzehntel | Rumble | sofort oder 1/16 (SLICE Q) |
| 3 THROW | hebt den Send der Ziele auf THROW; Kick → Rumble-Send; Wiederholungen klingen aus | THROW TO: KICK, RUMBLE, PERC, SYNTH, T3–T8 | sofort |
| 4 BAND | verengt auf einen Bandpass (Rumble: Sub weg, raue Mitten bleiben) und fährt beim Lösen wieder auf | BAND TO | sofort |
| 5 REPEAT | wiederholt den letzten Ausschnitt (1/8, 1/16, 1/32) des Ziels; der Sequencer läuft weiter, beim Lösen ist die Spur an der aktuellen Position | REPT TO, REPT DIV | sofort oder 1/16 (REPT Q) |
| 6 FREEZE | hält die Hall-Fahne bei geschlossener Einspeisung; mit SLICE und Filtern kombinierbar | Rumble | sofort |

Loslassen sofort oder auf der nächsten Eins (RELEASE). Die Dry-Kick bleibt bei Rumble-Punch-ins hörbar.
**Priorität:** Punch-in > Fill > Accent-Modulation > Lock des aktuellen Steps > Grundwert; das Makro wirkt
obendrauf. Punch-ins schreiben nie ins Projekt: Beim Loslassen gilt, was dann gilt (Lock des aktuellen Steps oder
Grundwert). Ein Recall ändert die Grundwerte, gehaltene Punch-ins bleiben darüber. Stop, Ende der PERFORM-Ebene,
Fokusverlust (Browser) und Pointer-Cancel lassen alles los. Ein REPEAT wiederholt mono.

Weitere Live-Funktionen: **Snapshot / Recall** (Pattern, Locks, Mutes, Klang- und Effektwerte; Recall sofort,
auf dem Beat oder der Eins: RECALL Q; Fahnen laufen durch). Beim Laden wird automatisch ein Snapshot genommen –
RECALL führt also immer nach Hause. Recall schreibt in das Pattern zurück, aus dem der Snapshot stammt, und
schaltet dorthin; Tempo, Master, LIFE und die Live-Einstellungen (Quantisierungen, Punch-Ziele) bleiben, wie sie
gerade sind. **Undo** (SEL + HOME) nimmt den letzten zerstörenden Schritt zurück – Machine laden, Kurven-Preset,
Step löschen, Pattern kopieren, Recall, Live-Aufnahme –, nochmal SEL + HOME stellt ihn wieder her; Tempo, Mutes und
das laufende Pattern bleiben dabei (Undo kennt das laufende Pattern mit seinen Locks und die Klangwerte) ·
**16 Patterns** (PAT Q; jede Spur läuft mit ihrer
Phase weiter oder startet neu, Einstellung pro Spur; die Position ist (Schritte seit Start − Ursprung) mod neue
Länge) · **Spur-Loops** 2/4/8 Steps (gehalten; die Hintergrundphase läuft weiter, Rückkehr auf dem nächsten Step an
die Hintergrundposition) · **Fill** (gehalten: FILL-Trigs spielen; optional FILL SND öffnet den Rumble-Send, FILL
SHP wählt Shape A/B) · **Makro** (gehalten: Rumble dünner, Hats offen, Synth-Delay höher, gleitet in ~250 ms hin und
zurück; Stärke MACRO).

## Am FM-1

Die Bedienung folgt den großen FM-1-Firmwares (JUNGLE OS 0.5, TONIC): **Antippen öffnet eine Seite, Halten ist eine
Ebene, solange gehalten; Loslassen ist immer sicher.** FX und ARP werden erst zur Ebene, wenn sie 0,3 s gehalten
werden oder dabei eine Taste kommt; kurz angetippt öffnen sie nur ihre Seite.

**Die Tastatur hat drei Modi** (unten rechts angezeigt; die REC-LED zeigt ihn):

| Modus | Wie | Weiße und schwarze Tasten |
|---|---|---|
| **KEYS** (Start) | – | spielen die gewählte Spur chromatisch (F3–G5), OCT−/OCT+ verschieben um Oktaven (−4 … +3); SEL + Taste: mit Accent. Nichts wird geschrieben |
| **GRID** | REC antippen (REC leuchtet); nochmal: zurück zu KEYS | weiße 1–16 die Steps (antippen = Trig an/aus), schwarze 1–8 die Spur, 9–11 SEND CUT / RETURN MUTE / FREEZE; OCT−/OCT+ blättern die Steps. Step halten + K1–K4: Lock · + PRESET: Note · + ALGO: Trig-Bedingung (wie JUNGLE OS) · + SEQ: die Werte des Steps (zweimal: ACCENT, SLIDE, COND) · + REC: seine Locks löschen, ohne Locks den ganzen Step. SEL + weiße Taste: Accent |
| **LIVE REC** | REC halten + PLAY (startet die Wiedergabe; REC blinkt); REC antippen oder Stop beendet | wie KEYS; jede gespielte Note wird mit Note und Accent in den nächstgelegenen Sechzehntel der Spur geschrieben (liegt er knapp vor dem Playhead, spielt er dort in diesem Durchgang nicht noch einmal) |

Die Spur wählt in KEYS **SELECT**, in GRID und in den Ebenen auch die schwarzen Tasten 1–8. In KEYS ist die Tastatur
monophon pro Spur: Lässt man eine Taste los, während eine andere noch gehalten ist, spielt die gehaltene wieder. Die
Kick spielt auf jeder Taste denselben Schlag. Auf der RUMBLE-Spur spielen die Tasten Ghost-Hits in den Rumble, zwei
Oktaven tiefer gelegt: Das C in der Mitte (5. weiße Taste) ist die Tonhöhe der Kick.

**Der Bildschirm** ist wie bei TONIC gezeichnet (1-Bit-OLED-Optik, TONICs Pixelfonts): oben das Pattern im Kasten und der Name der Spur im Balken ihrer Farbe, darunter die Seiten der Gruppe als Reiter, links die Pegel der acht Spuren und des Masters, zwei Reihen mit je vier Werten in Kästen über ihren Namen (die Reihe, die K1–K4 drehen, dick umrahmt; ein Lock in Cyan), unten die 16 Steps der Spur, die Spur und das Tempo. Ein gedrehter Knob zeigt Namen und Wert groß unten; gehaltene Knöpfe (FX, ARP, SEL) bekommen den ganzen Bildschirm mit dem, was die Tasten dann tun.

**HOME – die Spurübersicht.** Alle acht Spuren als Zeilen: jede Spur in ihrer festen Farbe,
Nummer und Machine, LEVEL als Balken, die 16 Steps des Fensters, in dem der Playhead gerade steht (Accent höher), der Playhead darunter,
ein laufender Loop als Strich vor den Steps; stumme Spuren grau und durchgestrichen, die gewählte Spurnummer invertiert. K1–K4: LEVEL, PAN, SEND, FLTR (DJ-Filter) der gewählten Spur; auf der
RUMBLE-Spur R SND (Send der Kick in den Rumble), LEVEL (Return), TONE, DECAY. Das Tempo liegt nicht mehr auf einem
Knopf der ersten Reihe (kein versehentlicher Sprung): SEL + SELECT oder GLOBAL.

**Kopfzeile:** FRZ / CUT / RM zeigen FREEZE, SEND CUT und RETURN MUTE, ein blinkendes Q einen wartenden Mute oder
Recall. **SAVE blinkt**, solange das Projekt ungespeicherte Änderungen hat.

**Machine wechseln, ohne Unfall:** PRESET drehen wählt nur aus (der Name steht groß im Bild), **OCT+ lädt**, OCT−
behält den alten Klang; nach 4 s verfällt die Wahl. „---“ (Spur leer) gibt es nur mit SEL. Dasselbe gilt auf
der SHAPER-Seite für die Kurven-Presets und auf RUMBLE und SPACE für die Rumble-Presets. Ein Laden lässt sich mit SEL + HOME zurücknehmen.

**ARP gehalten (PATTERN):** weiße 1–16 die Patterns, SEL + weiße: das laufende dorthin kopieren, REC: das
laufende leeren, schwarze 1–8 Mutes, **SEL + schwarze 1–8: Solo** (alle anderen stumm, nach MUTE Q; nochmal: alle
zurück). K1 **MORPH** – der Klang gleitet vom jetzigen Stand zum Snapshot (stetige Werte blenden, Schalter und
Auswahlen wechseln auf halbem Weg; Tempo, Master und Live-Einstellungen bleiben). Mit SEL + OCT+ einen Snapshot
speichern, wegschrauben, mit MORPH zurückgleiten oder mit OCT− springen (MORPH TO SCENE 1–4: zu einer Szene statt
zum Snapshot). K2 PAT Q, K3 MUTE Q, K4 SWING.

**GLO gehalten (MUTE · SZENEN):** weiße oder schwarze 1–8 schalten die Spuren stumm (MUTE Q), SEL + Taste Solo,
weiße 16 alle zurück; **weiße 9–12 Szene 1–4 abrufen** (RECALL Q), **SEL + weiße 9–12 speichern**. Gespeicherte
Szenen leuchten, eine wartende blinkt. K1 MUTE Q, K2 MORPH, K3 MORPH TO, K4 RECALL Q.

**SEL + REC: Zufall im Sweetspot** – die Parameter der Spur-Machine springen zwischen ihren jetzigen Wert und den
Grundwert plus etwas Zufall, nie in die äußeren 5 % (TUNE und GLIDE bleiben). SEL + HOME nimmt es zurück.

**Autosave** (wie JUNGLE OS und TONIC): gestoppt, 3 s keine Bedienung, Fahnen still und etwas geändert – das Projekt
wird gespeichert („SAVED“).

**Knöpfe:** schnell gedreht bewegen sie sich dreimal so weit (ein DJ-Filter-Sweep in einer Handbewegung), mit SEL
fein. Pegel und Sends (LEVEL, MASTER, R LEVEL, FX LEVEL, SEND, THROW, FILL SND) laufen quadratisch: feine Schritte um
0 dB, kein toter Bereich unten. TUNE der Bass- und Synth-Machines rastet auf Halbtönen ein (SEL: Zehntel), damit
ein Dreh in der Tonart bleibt.

| Knopf | Antippen (nochmal: nächste Reihe der Seite, nach der letzten die nächste Seite der Gruppe – wie TONIC; SEL + Knopf: zurück, außer FX und LFO; „1/2“ im Kopf zeigt die Reihe) | Halten: Ebene, solange gehalten |
|---|---|---|
| HOME | Spurübersicht | – |
| SEQ | Spur: LENGTH, RESET (Takte), PAT SW (Neustart/weiterlaufen), SWING; mit gehaltenem Step (GRID): NOTE, MICRO, RATCHET, GATE; SEQ nochmal (Step weiter gehalten): ACCENT, SLIDE, COND | **SEQ + weiße Taste:** die Spur endet dort; SEQ + OCT+/−: Steps 17–64 |
| EDIT | SOUND: die acht Parameter der Machine (Bass/Synth: erst der Klang, in der zweiten Reihe TUNE und GLIDE; Rumble-Spur: ihre Lock-Parameter) → TRK FX: FLTR, RESO, DRIVE, CRUSH / LEVEL, PAN, SEND | **MACHINE** (halten, 300 ms oder sofort mit einer Taste): jede Machine auf ihrer Taste – weiße 1–9 und schwarze 7–8 Percussion, weiße 10–14 Bass, schwarze 1–6 Synth, schwarz 11 leer; auf der Kick weiße 1–4. Ein Druck lädt sofort (SEL + HOME nimmt es zurück), die gerade spielende leuchtet; K1–K4 die erste Klangreihe der neuen Machine zum Anhören |
| ENV | RUMBLE (R SND, DECAY, TONE, LEVEL / DUCK, LENGTH, GRIT, SIZE) → SPACE (ROUTE, SYNC, FEEDBK, WIDTH / HP, RESO, GHOST, PRE DRV / CHARACTR, PRE SYNC, PREDLY, DAMP); PRESET: Rumble-Preset, OCT+ lädt | – |
| LFO | SHAPER (mit Kurve; PRESET wählt ein Kurven-Preset, OCT+ lädt es) | – |
| FX | FX DELAY → MASTER (FLTR, RESO, LOW, HIGH / DRIVE, GLUE, LEVEL) → PUNCH (Ziele, Quantisierung) → ACCENT | **PERFORM**: weiße 1–6 die Punch-ins CUT, SLICE, THROW, BAND, REPEAT, FREEZE; 7 Fill; 8 Makro; 9–11 Loop 2/4/8 der gewählten Spur – alles gehalten; schwarze 1–8 Spur, 9–11 Rumble-Schalter; K1–K4 die Live-Regler: Master-DJ-Filter, R SND (Send der Kick in den Rumble), Rumble-TONE, THROW-Stärke (die Ziele der Punch-ins stehen auf der PUNCH-Seite). FX loslassen lässt alles los (auch einen Loop, der noch auf seinen Step wartet) |
| ARP | LIVE: MUTE Q, RECALL Q, PAT Q, Fill-Send / Fill-Shape, Makro-Stärke, MORPH, MORPH TO; PRESET: das Pattern | **PATTERN**: weiße 1–16 Pattern (PAT Q), SEL + weiße: das laufende dorthin kopieren, REC: das laufende leeren; schwarze 1–8 Spur stumm/laut (wann: MUTE Q, sofort/Beat/Eins; nochmal vor dem Wechsel: zurückgenommen), SEL + schwarze: Solo; SEL + OCT+ Snapshot speichern, OCT− Recall; K1 MORPH, K2 PAT Q, K3 MUTE Q, K4 SWING. Ist PERFORM eingerastet, beendet ARP es |
| GLO | GLOBAL: TEMPO, SWING, LIFE, MASTER / RUMBLE LEVEL, FX LEVEL | **MUTE · SZENEN**: weiße oder schwarze 1–8 Spur stumm/laut (MUTE Q), SEL + Taste Solo, weiße 16 alle zurück; weiße 9–12 Szene abrufen (RECALL Q), SEL + weiße 9–12 speichern; K1 MUTE Q, K2 MORPH, K3 MORPH TO, K4 RECALL Q |
| REC | GRID an/aus (bei LIVE REC: Aufnahme aus) | + PLAY: LIVE REC an/aus |
| SAVE · PLAY | Projekt in den Flash, nur gestoppt (der Flash unterbricht den Ton) · Start/Stop (lässt alles los, beendet LIVE REC) | – |
| OCT− / OCT+ | KEYS: Oktave · GRID: Steps 1–16 / 17–32 … bis 64 | – |

**Effekte.** Jede Spur mit Klang (Kick, 3–8) hat hinter ihrer Machine eine eigene Kette, vor Pan und Sends:
**FLTR** ein DJ-Filter (Mitte aus; links schließt ein Tiefpass, rechts öffnet ein Hochpass), **RESO** seine Resonanz,
**DRIVE** Sättigung (pegelkorrigiert), **CRUSH** Bit- und Sample-Raten-Reduktion. Alle vier sind pro Step lockbar.
Der **Master** liegt hinter allem und vor dem Limiter: DJ-Filter mit Resonanz, **LOW**/**HIGH** als Shelf (±12 dB
bei ca. 150 Hz / 5 kHz), **DRIVE** und **GLUE** (Bus-Kompressor: mehr Glue = tiefere Schwelle, höhere Ratio, mit
Make-up). Auf Neutral (Filter in der Mitte, alles 0) ist jede Stufe abgeschaltet und kostet keine Rechenzeit.

| Immer | |
|---|---|
| GRID: weiße Taste halten + K1–K4 | Lock auf diesen Step (SEQ-Seite: die Werte des Steps) |
| GRID: weiße Taste halten + PRESET / ALGO | Note des Steps / Trig-Bedingung |
| GRID: SEL + weiße Taste | Accent an/aus |
| SELECT | Spur wählen (1 KICK, 2 RUMBLE, 3–8) |
| ALGO · K1–K4 · PRESET | Reihe der Seite · ihre vier Werte · Machine der Spur wählen, OCT+ lädt (SHAPER: Kurven-Preset, RUMBLE/SPACE: Rumble-Preset, LIVE: Pattern) |
| SEL + HOME | Undo / Redo des letzten zerstörenden Schritts |
| SEL + REC | Zufall im Sweetspot für den Klang der Spur (mit Undo) |
| SEL + FX | PERFORM einrasten (für beide Hände auf den Tasten); FX beendet es |
| SEL + PLAY · SEL + LFO · SEL + SELECT · SEL + Knob | Panik (Stop, alles los, Fahnen stumm) · Shape A/B (nach SH QUANT) · Tempo · fein |
| TEMPO | ganze BPM pro Raste, mit SEL Zehntel |
| Step halten + Knob | Lock nur, wo er wirkt: Spur-Parameter immer, Rumble-/Shaper-Parameter nur auf KICK und RUMBLE; sonst ändert der Knob den Grundwert (das Popup zeigt LOCK nur bei einem Lock). 4 Locks pro Step („LOCKS FULL“: REC löscht) |
| SEL allein | nächste Reihe / Seite der Gruppe |
| MASTER · USB-/TRS-MIDI | Lautstärke · Start/Stop; Noten 36–43 (jeder Kanal) spielen Spur 1–8 (Velocity > 100 = Accent), Note-Off schließt das Gate |

Beim Einschalten zeigt TECHNOBOX HOME und lädt das gespeicherte Projekt, sonst das eingebaute Demo „Dry Hypnotic“.

![HOME: Spurübersicht beim Spielen](img/fm1-home.png) ![FX gehalten: PERFORM](img/fm1-perform.png)
![ARP gehalten: PATTERN](img/fm1-song.png) ![SEQ mit gehaltenem Step](img/fm1-seq.png) ![ENV: RUMBLE mit Kurve](img/fm1-rumble.png)
![EDIT, zweite Seite: Spur-Effekte](img/fm1-trackfx.png) ![FX, MASTER](img/fm1-master.png) ![KEYS: Spur 8 eine Oktave höher](img/fm1-keys.png)

## Im Browser

Seite öffnen, **Audio starten** klicken (Browser-Regel: Ton erst nach einer Nutzeraktion). Das Demo-Kit ist
geladen, **Leertaste** oder **Play** startet.

| | |
|---|---|
| Step-Raster | Klick/Tipp = Trig. Rechtsklick, Shift-Klick, langes Drücken oder „Steps wählen“ = Step bearbeiten |
| Step-Editor | Trig, Accent, Micro, Ratchet, Bedingung; Lock-Modus an: jeder lockbare Regler schreibt einen Lock (blau) |
| Regler | ziehen (Maus/Touch, Shift = fein), Pfeiltasten, Bild↑/↓, Pos1/Ende; Doppelklick/-tipp = Standardwert |
| RUMBLE | Preset wählen + Laden (Undo holt den alten Klang); Hauptseite SEND, DECAY, TONE, LEVEL, DUCK, LENGTH, GRIT, SIZE; Send Cut, Return Mute, Freeze, Shape A/B direkt; Reiter SPACE (wie am FM-1, mit CHARACTR, PRE SYNC, PREDLY, DAMP) und EXPERT (alles Übrige) |
| VOLUME SHAPER | Kurve A oder B bearbeiten: Punkt ziehen, auf freie Fläche tippen = neuer Punkt (max. 8), Segmenttyp, Löschen, Preset anwenden; grüner Balken = aktuelle Verstärkung |
| PERFORM | Punch-in-Bank (Maus/Touch halten, Tasten 1–6), Makro, Loop 2/4/8, Snapshot, Recall, Szene 1–4 (Klick: abrufen, Umschalt+Klick: speichern), Pattern 1–16 (Umschalt+Klick: das laufende dorthin kopieren), Pattern leeren, Undo, Einstellungen mit MORPH TO |
| FX-DELAY · ACCENT | FX-Delay und die drei Accent-Ziele |
| Status | wartende quantisierte Aktionen, Pegel, Event-Log |
| Dateien | Kit wählen, Speichern/Laden (lokal im Browser), Export/Import `.tbx`, WAV-Render Takt a–b |
| MIDI | optional; ohne MIDI läuft alles |

Tastatur: Leertaste Play/Stop · 1–6 Punch-ins (halten) · F Fill · M Makro (halten) · Q Send Cut · W Return Mute ·
E Freeze · B Shape A/B · [ / ] Spur · ←/→ Step · Enter Trig · Esc Editor schließen. Fokusverlust lässt alles los.

Der **FM-1-Emulator** (`make serve-emu`, http://localhost:8081/) zeigt dieselbe Firmware im originalen Panel.

![Browser-Emulator](img/emulator-desktop.png)

## Projektdatei (.tbx)

Textformat, versioniert (`TECHNOBOX-PROJECT 1`), identisch auf Gerät, im Browser und in den Tests. Syntax:
Kopfkommentar in `core/tb_project.c`. Ein Import mit Fehler wird mit Zeilennummer abgewiesen; das laufende
Projekt bleibt unverändert.

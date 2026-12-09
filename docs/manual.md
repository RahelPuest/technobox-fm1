# TECHNOBOX – Bedienungsanleitung (1.0.0)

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
  IN- und RET-Drive werden ab ca. 18 dB nicht mehr leiser nachgeregelt: mehr Drive = mehr Zerrung bei etwa
  gleichem Pegel. Der FB-Drive in der Delay-Schleife verstärkt nie (kleine Pegel gehen mit höchstens 1 durch, FB TRIM
  höchstens 0 dB; 0–36 dB am Regler sind dort 0–12 dB in die Sättigung): laute Echos knurren, leise laufen sauber aus,
  jede Schleife unter FREEZE klingt ab.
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
  - Percussion: RIM, SCRAPE, SKIN, WIRE, BURST, NOISE HATS (**Note 46 = offen**, eine Spur = gemeinsamer Choke),
    RIDE, SNARE, METAL, MODAL, COWBELL, CLAP, TOM.
  - Bass/Synth (spielen die Step-Note + TUNE): IMPULSE BS, RES PAIR, FILT VOICE, FB STAB, PULSE BASS, FM BASS,
    RES BASS, CHORD STAB, FM HOOK, SYNC LEAD, RES DRONE, REESE, SUB BOOM, HOOVER, 303.
  - Jede Machine auf 3–8 hat seit 1.0 **vier Klangregler** und dieselben Spielregler (siehe „Neu in 1.0.0“).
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

## Neu in 1.0.0 (2026-12-09): Machines mit vier Reglern, ein echtes Spurfilter, F-ENV

Die Machines der Spuren 3–8 funktionieren jetzt wie bei einer Groovebox der EMX-Art: **vier Klangregler** pro Machine
mit großen Sweetspots, dazu dieselben Spielregler überall und ein gemeinsames Filter mit eigener Hüllkurve. Die Kick-
Machines und der Rumble bleiben, wie sie waren. Alte Projekte und Kits laden, ihre Machine-Regler stehen aber auf
anderen Plätzen: die mitgelieferten Kits sind neu abgestimmt.

- **SOUND (Seite 1): A, B, C, D** – die vier Klangregler der Machine. Jeder ist über den ganzen Weg brauchbar; ein
  Ausgleich hält den Pegel beim Drehen etwa gleich (Ausnahmen mit Absicht: SWELL, TAIL, OPEN, die 303-DELAY).
- **PLAY (Seite 2): TUNE** (Halbtöne; bei Percussion PITCH in Hz, bei HATS und CLAP „TONE“), **DECAY**, **GLIDE**
  (Slide-Zeit; bei Percussion leer) und **ACCENT**.
- **FILTER (FX-Seite 1): CUTOFF** (20 Hz–20 kHz), **RESO**, **TYPE** (LP24 tief, LP12 offener, BP ein Band, HP
  dünnt aus), **DRIVE**. Das Bild zeigt die Kurve des Typs, gepunktet den Höchststand der Hüllkurve, cyan den
  Cutoff gerade jetzt.
- **F-ENV (FX-Seite 2): ATTACK, DECAY, AMOUNT** – jeder Schlag öffnet das Filter (AMOUNT negativ: schließt es), bis
  zu sieben Oktaven; ein Accent schiebt es weiter. Bei ATTACK 0 wirkt sie schon auf den Schlag selbst.
- **Voicing:** Jede Machine bringt beim Wählen ihr Filter mit – PULSE BASS, REESE, CHORD, SYNC, HOOVER und die 303
  kommen gefiltert (Cutoff, Reso, Typ, F-ENV), alle anderen offen. Ihre eigenen Filter sind dafür entfallen.
- **MOD ENV** (FX-Seite 3) und **LFO** wie in 0.9.2; neue Ziele: **CUTOFF** (vorher FLTR) und **TUNE** (P5: Vibrato,
  Pitch-Knick per MOD ENV).
- **ACID und 303 sind eine Machine:** die 303 (WAVE, ACCENT, DIST, DELAY; PLAY: TUNE, DECAY, GLIDE; ENV MOD auf dem
  Platz von AMOUNT). Ihr Ladder-Filter nimmt CUTOFF, RESO und F-ENV DECAY der Spur; das Spurfilter selbst ist bei
  ihr aus. Projekte mit ACID laden die 303.

| Machine | A | B | C | D |
|---|---|---|---|---|
| RIM | TONE | SPREAD | CLICK | DIRT |
| SCRAPE | SWEEP | DIRECT | Q | RATE |
| SKIN | TENSION | STRIKE | NOISE | BEND |
| WIRE | DAMP | BURST | TONE | DIRT |
| BURST | COUNT (2–4) | SPACING | Q | TAIL |
| NOISE HATS | METAL | OPEN | RING | DIRT |
| RIDE | BELL | TONE | SPREAD | STICK |
| SNARE | SNAPPY | TONE | SPREAD | BEND |
| METAL | RATIO | INDEX | RING | TONE |
| MODAL | MATERIAL | STRIKE | POSITION | NOISE |
| COWBELL | RATIO | TONE | HIT | LO-FI |
| CLAP | SPREAD | COUNT (1–5) | FOCUS | SNAP |
| TOM | BEND | NOISE | TONE | STICK |
| IMPULSE BS | BALANCE | RATIO | HOLLOW | DRIVE |
| RES PAIR | RATIO | BEND | MOVE | DRIVE |
| FILT VOICE | VOWEL | SPREAD | LEAK | DRIVE |
| FB STAB | COUPLING | INTERVAL (0, 3, 4, 5, 7, 10, 12 st) | EXCITE | TONE |
| PULSE BASS | WIDTH | PWM | SUB | DRIVE |
| FM BASS | RATIO (0,5 … 8) | INDEX | BITE | FEEDBK |
| RES BASS | TONE | NOISE | SUB | PUNCH |
| CHORD STAB | TYPE (Quinte, sus2, Moll, sus4, m9) | DETUNE | SPREAD (eng, offen, weit) | DRIVE |
| FM HOOK | RATIO | INDEX | IDX DEC | FEEDBK |
| SYNC LEAD | SWEEP | SWP DEC | RATIO | DRIVE |
| RES DRONE | SPREAD | SWELL | Q | BODY |
| REESE | DETUNE | MOTION | SUB | GRIT |
| SUB BOOM | P ENV | HARMON | CLICK | DRIVE |
| HOOVER | WIDTH | BEND | CHORUS | DRIVE |
| 303 | WAVE (Saw → Square) | ACCENT | DIST | DELAY |

- **HOME** (Spur): LEVEL, PAN, SEND, CRUSH. **RANDOM** würfelt nur die vier Klangregler.
- **Projektdatei:** neue Spur-Parameter `ftype`, `fe_atk`, `fe_dec`; `flt` ist jetzt der Cutoff (0–1). Werte, die dem
  Voicing der Machine entsprechen, werden nicht geschrieben.

## Neu in 0.9.2 (2026-12-09): MOD ENV, mehr LFO-Ziele, Rumble-Presets mit Machine, engere Regelwege

- **MOD ENV** (ENV, Reiter MOD ENV; jede Spur außer der Rumble-Spur): eine Hüllkurve, die jeder Schlag der Spur
  startet – **ATTACK** (0–2000 ms), **DECAY** (10–8000 ms, bis etwa 1 %), **DEPTH** (±, negativ zieht nach unten),
  **DEST** (das Ziel, dieselbe Liste wie beim LFO). Sie steigt von dort, wo sie gerade ist (kein Knacks bei schnellen
  Noten); mit ATTACK 0 wirkt sie schon auf den Schlag selbst (Filter-Pluck, Pitch-Knick, Pan-Wurf). Das Bild zeigt
  ihre Form und, cyan, wo sie gerade steht.
- **Mehr Ziele für LFO und MOD ENV:** neben LEVEL, PAN, SEND, P1–P8, FLTR, RESO, DRIVE, CRUSH jetzt auch **DUCK**,
  **ACCENT** und die Ziele des Songs: **R TONE**, **R DECAY**, **R LEVEL** (der Rumble), **SH DEPTH** (der Shaper),
  **DLY FB**, **DLY LVL** (das FX-Delay) und **M FLTR** (der Master-Filter). So moduliert etwa der LFO einer Hat-Spur
  den Rumble-Ton im Takt, oder die MOD ENV der Clap öffnet bei jedem Schlag den Master-Filter. Die Song-Ziele bewegen
  sich entlang des Reglers (TONE und DECAY in Oktaven); mehrere Spuren auf demselben Ziel addieren sich.
- **P1–P8 mit Namen:** Das Ziel zeigt den Namen des Machine-Reglers (bei der 303 etwa CUTOFF, ENV MOD, ACCENT).
- **Behoben:** Auswahl-Regler einer Spur (LFO RATE, WAVE, DEST, Duck-SOURCE) schalten jetzt mit jeder Rastung eine
  Auswahl weiter; vorher blieben sie stehen.

- **PRESET auf der RUMBLE-Spur** wählt jetzt ein Rumble-Preset (vorher: „NO MACHINE“); **OCT+ lädt** es, OCT−
  behält das alte, SEL + HOME nimmt das Laden zurück. Auf den FX-Seiten RUMBLE, SPACE, MACHINE wie bisher.
- **Jedes Preset bringt seine Machine mit.** Zu den sechs HALL-Presets (DARK HALL, WAREHOUSE, DUB, GRIND, BANDS,
  TIGHT) kommen je zwei für die anderen Machines:
  **ROLL DEEP** / **ROLL BITE** (ROLLER: rund mit Sub / heller, resonanter, kürzer),
  **RESO DRONE** / **RESO CHORD** (RESONATOR: dunkler Grundton / Grundton, Quinte, Oktave verstimmt),
  **TAPE DUB** / **TAPE WORN** (DUB TAPE: punktierte Echos / langsame, verschliffene Viertel),
  **SMEAR** / **SMEAR REV** (SMEAR: Körnerwolke / lange Körner rückwärts, eine Oktave tiefer).
  So springt man mit PRESET + OCT+ von einem guten Punkt zum nächsten und dreht von dort.
- **Engere Regelwege, mehr Sweetspots:** DECAY 0,3–12 s (vorher bis 20), TONE 60–2500 Hz (vorher bis 6000),
  HP 20–300 Hz (vorher bis 1000), PRE DRV, GRIT und FB AMT bis 24 dB (vorher 36). Der Regelweg liegt damit dort,
  wo der Rumble klingt; die Kits bleiben unverändert. Ältere Projekte mit Werten außerhalb werden beim Laden auf
  die Grenze gesetzt.

## Neu in 0.9.1 (2026-12-09): Bilder unter der Seite

Unter den vier Werten zeigt jede Seite jetzt ein Bild über einen Takt (die gestrichelten Linien sind die Viertel,
die cyanfarbene Linie die Stelle im Song):

| Seite | Bild |
|---|---|
| SEQ (Bass, Synth) | die Noten als Rolle: lange Noten lang, Accents orange, Slides verbunden, der gehaltene Step cyan |
| SEQ (Kick, Percussion), EDIT, ENV › AMP | die Hüllkurve der Spur, wie sie klingt: ihr Pegel im letzten Takt, dort geschrieben, wo der Song steht |
| ENV › FILTER | der Frequenzgang des Spurfilters (20 Hz–20 kHz), die Cutoff markiert |
| LFO | die Welle des LFO über einen Takt (längere Zyklen: ein Zyklus), ihre Tiefe als Ausschlag, das Ziel als Text |
| LFO › DUCK | der Pegel, den das Ducking durchlässt, und die Schläge, die ducken (die Kick-Trigs oder der feste Takt) |
| FX › DELAY, DLY OUT | die Echos eines Schlags, jedes um das Feedback leiser |
| RUMBLE, SPACE, MACHINE | die Hüllkurve des Rumble |
| MASTER, GLO, LIVE | die Hüllkurve des Masters |

Die Hüllkurve zeigt den mittleren Pegel (der Limiter macht die Spitzen gleich) und ist auf das Lauteste des
Takts skaliert.

![SEQ einer 303: die Notenrolle](img/fm1-viz-notes.png) ![EDIT: die Hüllkurve](img/fm1-viz-out.png)
![LFO › DUCK im Viertel](img/fm1-viz-duck.png) ![FX › DLY OUT: die Echos](img/fm1-viz-echoes.png)

## Neu in 0.9.0 (2026-12-08): 303, Ducking für jede Spur, lange Noten

- **303** (neue Bass-Machine, EDIT halten, OCT+, weiß 13): Säge in ein resonantes Ladder-Filter mit den sechs
  Reglern des Originals – TUNE, CUTOFF, RESO, ENV MOD, DECAY, ACCENT –, der Slide fest auf 60 ms wie beim Original.
  Danach **DIST** (ein Verzerrer) und **DELAY** (Send in das FX-Delay; dessen Zeit auf FX › DELAY). Ein Accent
  öffnet das Filter über einen „Kondensator“: Accents hintereinander klettern höher (der typische 303-Wow).
- **SEQ, Reiter 303** (SEQ dreimal tippen; Spuren 3–8):
  - **LINE** nach rechts drehen: eine neue Acid-Linie über die Spurlänge – Noten der Skala auf C, Accents und Slides
    in Paaren, ein paar Pausen. Jeder Dreh eine neue; SEL + HOME holt die vorige zurück. Locks bleiben.
  - **SCALE**: MINOR, PHRYG, DORIAN, PENTA, OCTAVE. **DENS**: wie viele Steps spielen (20–100 %).
  - **KEYS**: was eine GRID-Taste setzt – TRIG (wie immer), ACCENT oder SLIDE (setzt auch den Trig). Die Tasten
    leuchten dann für Accents bzw. Slides. So gibt man eine Linie ein wie an der 303: erst Noten, dann Accents,
    dann Slides.
- **Ducking für jede Spur** (LFO, Reiter DUCK; Spuren 3–8): **DUCK** wie tief, **SOURCE** wogegen – KICK (die
  gehörte Kick, wie bisher) oder ein fester Schlag 1/16, 1/8, 1/4, 1/2 im Takt des Songs (pumpt auch ohne Kick),
  **RETURN** wie schnell es zurückkommt (0,25×–4×). DUCK ist dafür von ENV › AMP auf die LFO-Taste gewandert.
- **Notenlänge bis 16 Steps:** GATE (Step halten, SEQ, Reiter STEP, K4) geht in 5 % bis 200 %, dann in ganzen
  Steps bis 16 („3 ST“ … „16 ST“). Eine spätere Note wird vom Ende einer früheren, langen nicht mehr abgeschnitten.
- **Bildschirm:** Die Zellen sind größer und luftiger, die Reiter stehen mittig zwischen Kopf und Zellen, die
  „NXT/THN“-Zeilen sind weg.
- **Acid-Demo:** Slot 2 lädt, solange er leer ist, das Kit „Acid Duck“ (303, ein Drone im Viertel geduckt, ein
  Chord-Stab gegen die Kick); auch als `kits/06-acid-duck.tbx`. Im Studio: Knopf **303-Linie** mit Skala, und
  DUCK, DUCK GEGEN, DUCK RETURN pro Spur.
- Projekte mit 303, DUCK SOURCE/RETURN oder Noten über 2 Steps lesen erst Versionen ab 0.9.0.

## Neu in 0.8.0 (2026-12-08): Bedienung, Bildschirm, FINISH

Nach dem Vorbild von Elektron (eine Taste, eine Seite) und OP-Z (vier Regler, vier Werte):

- **Eine Seite = K1–K4.** Auf dem Bildschirm stehen genau die vier Werte, die die Regler drehen – keine zweite,
  versteckte Reihe mehr. Die Seiten einer Taste sind ihre Reiter: antippen die erste, nochmal die nächste, SEL + Taste
  die vorige, ALGO blättert. Unter der Seite steht, was der nächste Tipp zeigt.
- **Die Tasten wie beschriftet:** EDIT der Klang, ENV Filter und Amp, LFO der LFO der Spur und der Shaper, FX die
  Effekte (Rumble, Space, Machine, Delay, Master), ARP Live, GLO die Einstellungen (Global, Punch, Accent).
- **Lesbare Namen:** breitere Kästen (sieben Zeichen statt fünf), und der gedrehte Regler zeigt seinen Namen
  ausgeschrieben.
- **Der Bildschirm als Datenblatt:** Weiß auf Schwarz, Grau für Namen und Linien, Orange als einzige Signalfarbe
  (der gedrehte Wert, Akzente, Locks), Cyan für die gewählte Spur und den Playhead. Jeder Wert in einer Zelle mit
  Knopfnummer (01–04) und Strichcode, die Steps mit ihrer Nummer in Hex, das Pattern als „P01“, die Seite als
  „03>10“. Die Spuren haben keine eigenen Farben mehr; ihre Nummern unterscheiden sie.
- **FINISH** (FX, Seite FINISH; auch GLO, Seite TEMPO): die Endstufe zum Einschalten und Vergessen – Glue-Kompressor,
  Sättigung und Limiter in einem Schalter (OFF, SOFT, CLUB, HOT). Neue Projekte und die Kits starten mit CLUB
  (etwa −10,5 statt −13,5 LUFS). Alte Projekte klingen wie vorher (OFF); Projekte mit FINISH lesen erst Versionen
  ab 0.8.0.

## Neu in 0.7.0 (2026-12-07): Sequencer und Klang

### Sequencer

Die **SEQ-Seite** hat jetzt zwei Reihen. Ein weiterer Tipp auf SEQ wechselt zur zweiten Reihe.

| Reihe | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| 1 | LEN | RESET | PAT SW | **SPEED**: 1/4×, 1/2×, 3/4×, 1×, 3/2× (Triolen), 2× |
| 2 | **HITS**: Euclid, Treffer über die Länge verteilt | **ROT**: das Euclid-Muster drehen | **VARY**: nach rechts drehen verändert die Spur ein wenig | – |

- **SPEED** bezieht sich auf die Sechzehntel des Songs. 2× spielt eine 16er-Spur in einem halben Takt, 1/2× in zwei
  Takten, 3/2× in Sechzehntel-Triolen.
- **HITS** setzt die Trigs der Spur neu. Noten und Locks der Steps bleiben erhalten.
- **VARY** ändert zufällig Akzente, Noten (Oktave, Quinte oder Quarte, nur bei Bass und Synth), Ratchets und das
  Microtiming. Ab und zu kommt ein Trig dazu oder fällt weg.
- Drehungen an HITS, ROT oder VARY mit weniger als 1,5 s Pause zählen als eine Geste. **SEL + HOME** nimmt eine
  ganze Geste auf einmal zurück.

Mit einem **gehaltenen Step** hat SEQ eine dritte Seite LOCK mit **LTRIG (Lock-Trig)**. Ein Step mit LTRIG und
ohne Trig spielt keinen Ton. Seine Locks gelten aber ab diesem Step, zum Beispiel ein Filter, der mitten in einer
langen Note umschaltet.

**Spur kopieren:** Das CLEAR/INIT-Menü (ARP + REC halten, PRESET drehen) hat zwei neue Einträge:

| Aktion | Was passiert |
|---|---|
| COPY TRACK | merkt sich die gewählte Spur im laufenden Pattern |
| PASTE TRACK | schreibt sie auf die gewählte Spur, auch in einem anderen Pattern |

Zwischen zwei Machine-Spuren (T3–T8) wird alles übernommen: Machine, Klang, Länge, Steps und Locks. Auf die Kick
oder die Rumble-Spur gehen nur die Steps. PASTE nimmt die Quelle so, wie sie beim Einfügen ist. SEL + HOME macht
das Einfügen rückgängig.

### Klang

- **LFO pro Spur:** LFO antippen (die erste Seite).

  | Regler | Werte |
  |---|---|
  | RATE | 1/16 bis 16 Takte, im Tempo |
  | WAVE | SINE, TRI, SAW DN, SAW UP, SQUARE, RANDOM |
  | DEPTH | −1…1; 0 = aus; lockbar |
  | DEST | LEVEL, PAN, SEND, die acht Machine-Parameter (mit ihren Namen), FILTER, RESO, DRIVE, CRUSH |

  Der LFO läuft auch im Stopp und startet bei PLAY im Takt.
- **ACCENT** (ENV, Seite AMP) bestimmt, wie stark ein Akzent auf dieser Spur wirkt. 1 ist das bisherige
  Verhalten, 0 heißt: ein Akzent klingt wie ein normaler Step. Der Wert ist lockbar.
- **MACHINE** ist eine eigene Seite der FX-Taste (nach SPACE). Reihe 1 enthält die Machine und ihre Regler,
  Unbenutztes ist ausgeblendet. Reihe 2 enthält die eigenen Regler der Machine:

  | Machine | Eigene Regler |
  |---|---|
  | ROLLER | WAVE (Sinus bis Sägezahn), SUB (Sinus eine Oktave tiefer) |
  | RESONATOR | DETUNE (Quinte und Oktave auseinander, ein Chorus) |
  | DUB TAPE | FLUTTER (das schnelle Flattern über dem WOW) |
  | SMEAR | REVERSE (Anteil rückwärts gespielter Grains) |

  Alle Grundwerte klingen wie 0.6.1.

Im Browser gibt es die neuen Regler im Machine-Bereich (ACCENT, LFO) und unter dem Rumble-Tab MACHINE. Alte
Projekte laden unverändert. Projekte mit den neuen Funktionen lesen erst Versionen ab 0.7.0.

## Neu in 0.6.1 (2026-12-07): CLEAR / INIT, Code-Audit

Dazu ein vollständiges Code-Audit: Ein quantisierter Pattern-Wechsel spielt den ersten Step nicht mehr doppelt,
Motion-Spuren und die Pattern-Kette werden gespeichert, Kick-Send 0 und alle Trig-Bedingungen überstehen Speichern
und Laden, SMEAR mit FREEZE schaukelt sich nicht mehr auf, ein ROUTE-Wechsel bringt keine alte Fahne zurück, ein
Punch-in bleibt unter GLO/EDIT nicht mehr hängen; im Browser setzt die Shaper-Kurve den richtigen Punkt.

### CLEAR / INIT

**ARP halten + REC halten** öffnet CLEAR / INIT. Zuerst steht CLEAR PATTERN in der Kopfzeile. Wer weiter REC hält,
wählt mit **PRESET** eine andere Aktion. **REC 1 s halten** führt die gewählte Aktion aus, bei INIT ALL sind es 2 s.
Jedes Drehen startet die Haltezeit neu; wer früher loslässt, löst nichts aus. Ziel ist immer das laufende Pattern
(P01 …) bzw. die gewählte Spur (T1–T8).

| Aktion | Was passiert | Zurück |
|---|---|---|
| CLEAR PATTERN | Steps und Locks aller Spuren weg; Klänge, Machines und Längen bleiben | SEL + HOME |
| CLEAR TRACK | Steps und Locks der Spur weg; Klang, Machine und Länge bleiben | SEL + HOME |
| CLEAR LOCKS | nur die Locks der Spur weg, die Trigs bleiben | SEL + HOME |
| INIT SOUND | die Parameter der Machine auf ihre Grundwerte, Level/Pan/Send wie neu, Spur-FX aus; Machine und Steps bleiben | SEL + HOME |
| INIT PATTERN | das laufende Pattern wie in einem neuen Projekt: Standard-Kit, Länge 16, keine Steps, keine Locks | SEL + HOME |
| INIT ALL | ein neues, leeres Projekt im aktuellen Slot, nur im Stopp | SEL + HOME, solange nichts geändert wurde |

INIT ALL speichert ein geändertes Projekt vorher in seinen Slot. Bis zur ersten Änderung am neuen Projekt holt
SEL + HOME das alte zurück. Danach überschreibt der Autosave den Slot. Motion-Spuren, Szenen und die Pattern-Kette
bleiben bei allen Aktionen außer INIT ALL erhalten. Im Browser gibt es dafür die Knöpfe Pattern init, Spur leeren,
Spur-Locks weg und Sound init.

## Neu in 0.6.0 (2026-12-07): neue Machines, das Rumble als Machines

**Kicks** (Kick-Spur, EDIT halten, weiße Tasten 1–9; 5–9 sind neu):

| Kick | Klang | M4–M7 |
|---|---|---|
| BOOM | langer Sinus-Kessel, weicher Pitch-Fall, gestimmter Ausklang | SWEEP, SWP T, HOLD, CLICK |
| DISTORTED | Sinus durch harten Clip, tonaler Ausklang | DIST, SWEEP, SWP T, TONE |
| FM KICK | Kessel, von einem zweiten Sinus moduliert (Holz bis Metall) | INDEX, RATIO, IDX DEC, SWEEP |
| LOFI | 909-Körper mit weniger Bits und Abtastrate | BITS, RATE, SWEEP, CLICK |
| ANLG DRIFT | jeder Schlag minimal anders (Pitch, Sweep, Decay), warme Sättigung | DRIFT, SWEEP, SWP T, WARMTH |

**Spur-Machines** (EDIT halten, **OCT+** = Seite 2, OCT− = Seite 1; auf Seite 2 an denselben Stellen wie auf Seite 1):

| Machine | Taste (Seite 2) | Regler |
|---|---|---|
| CLAP | weiß 1 | TONE, Q, SPACING, COUNT, DECAY, HIT, SNAP, DRIVE |
| TOM | weiß 2 | PITCH, BEND, BEND T, DECAY, NOISE, TONE, STICK, DRIVE |
| REESE | weiß 10 | TUNE, DETUNE, FILTER, MOTION, RESO, DECAY, DRIVE, GLIDE |
| SUB BOOM | weiß 11 | TUNE, DECAY, P ENV, P TIME, DRIVE, HARMON, CLICK, GLIDE |
| HOOVER | schwarz 1 | TUNE, WIDTH, BEND, BEND T, CHORUS, FILTER, DECAY, DRIVE |

**Rumble-Machines** (Rumble-Spur, EDIT halten, weiße Tasten 1–5; oder FX, Seite MACHINE: die Machine und ihre Regler):

| Machine | Klang | Regler A / B / TUNE |
|---|---|---|
| HALL | das bisherige Rumble mit allen Routings (Standard, alte Projekte klingen gleich) | – |
| ROLLER | ein Bass-Ton auf dem PITCH der Kick, den jeder Schlag duckt und wieder anschwellen lässt; kein Hall | DUCK, DECAY, TUNE |
| RESONATOR | drei gestimmte Kammfilter (Grundton, Quinte, Oktave), von der Kick angeregt; DAMP dämpft | DECAY, CHORD, TUNE |
| DUB TAPE | Echo mit Bandeiern, Sättigung, dunkler werdenden Wiederholungen; Zeit und Feedback wie beim Delay | WOW, WEAR, – |
| SMEAR | Körner aus dem Send, zurückgeführt zu einem stehenden Teppich | GRAIN, SMEAR, PITCH |

ROLLER und RESONATOR folgen auch TRANSPOSE. HP, GRIT, TONE, Shaper, Freeze, Send Cut und die Punch-ins wirken auf alle
Rumble-Machines.

## Neu in 0.5.0 (2026-12-07)

| Funktion | Bedienung am FM-1 |
|---|---|
| **MIDI-Clock ein/aus** | GLO, Seite CLOCK: K1 CLK IN (folgt Clock, Start/Continue/Stop, Song Position), K2 CLK OUT (sendet F8/FA/FC über USB, Standard an). Mit CLK IN beginnt Start auf dem nächsten Tick, das Tempo folgt dem Mittel der letzten 24 Ticks. |
| **Pattern-Kette** | ARP gehalten (Pattern-Ebene): eine Pattern-Taste halten, weitere antippen. Jede Taste ist ein Glied von 4 Takten; dieselbe Taste nochmal: +4 Takte. Bis 8 Glieder. LIVE, dritte Reihe, K2 CHAIN schaltet die Kette an/aus. |
| **Motion Recording** | LIVE REC (REC + PLAY) und ein stufenloser Regler drehen: die Bewegung wird pro Sechzehntel aufgezeichnet (eine Spur von 64 Steps, bis 8 Spuren pro Projekt). REC halten + Regler: diese Spur löschen. Locks gehen vor Motion. |
| **Kick-Ducking** | LFO, Seite DUCK: DUCK, SOURCE (KICK oder 1/16–1/2), RETURN pro Spur (seit 0.9.0; vorher ENV › AMP); FX, Seite DLY OUT: K2 DUCK für das Delay. Rückkehr in etwa einem Sechzehntel. |
| **Ratchet-Rampen** | Step halten, STEP-Reihe 2, K4 RAMP: VEL UP/DN, PITCH UP/DN. |
| **Parallel-Drive** | FX, Seite M DRIVE, K4 D MIX (1 = voll, darunter parallel). |
| **FINISH** | FX, Seite FINISH (hinter M DRIVE), K1: OFF, SOFT, CLUB, HOT; auch GLO, Seite TEMPO, K3. Ein neues Projekt startet mit CLUB. |
| **Kick-Layer** | EDIT auf der Kick, Seite LAYER: LAYER (CLICK/NOISE/RIM), LYR LVL, LYR TUNE; lockbar. |
| **Tape Stop** | PERFORM (FX gehalten), weiße Taste 12 TAPE. Länge: GLO, Seite BRAKE (1/8, 1/4, 1/2). |
| **Riser** | ARP, Seite SONG, K3 RISER: solange MACRO gehalten wird, steigt ein Rauschen über 1–8 Takte. |
| **Bedingungen PRE / NOT PRE** | Step halten, ALGO: nach FILL/NOT FILL und EVERY folgen PRE und NOT PRE (das Ergebnis der letzten Bedingung dieser Spur). |
| **Spur verschieben/umdrehen** | SEQ halten + ALGO: Steps nach links/rechts; SEQ halten + PRESET: rückwärts. Ein SEQ-Halten ist ein Undo-Schritt. |
| **Transpose** | ARP, Seite SONG, K1 TRANSP (±12): Bass- und Synth-Sequenzen, live gespielte Tasten nicht. |
| **Undo/Redo, mehrstufig** | SEL + HOME: einen Schritt zurück (mehrmals: weiter zurück), SEL + OCT+: wieder vor. 10 KB Verlauf (meist 40+ Schritte). |
| **Projekt-Slots** | GLOBAL: PRESET wählt SLOT 1–4, OCT+ wechselt (nur gestoppt; das aktuelle Projekt wird vorher gespeichert). Der Slot bleibt nach dem Neustart. |
| **CPU-Schutz** | Über 88 % Last schaltet die Engine auf ECO 1 (Drives ohne Oversampling, Limiter ohne Zwischenwert-Suche), dann ECO 2 (Rumble-Modulation gröber); unter 50 % für 4 s zurück. Unten im Bild: `ECO1`/`ECO2` oder die Last ab 75 %. |

Neue Einträge in der Projektdatei: `chain P:B …`, `mot T|g NAME <128 hex>`, Step-Optionen `c=pre|npre`, `v=up|dn|pu|pd`.

## Bedienung am FM-1 (Audit 2026-12-07)

- **Sicher:** Pattern auf eines mit Steps kopieren nur mit zweitem Druck (und mit SEL + HOME rückgängig); Pattern
  leeren nur mit 1 s gehaltenem REC; ein wartender Szenen-Abruf oder Recall lässt sich zurücknehmen (dieselbe Taste
  oder SEL + HOME); Speichern prüft die Größe vor dem Schreiben, Autosave versucht es nach einem Fehler erst nach der
  nächsten Änderung wieder und wartet auch auf MIDI, gehaltene Tasten und einen stillen Ausgang; SAVE beim Spielen
  speichert beim Stopp.
- **Keine unsichtbaren Zustände:** eine PRESET-Wahl verfällt mit jeder anderen Bedienung (OCT+/OCT− blinken,
  solange sie gilt); auf der LIVE-Seite wechselt PRESET das Pattern erst mit OCT+; ein Knopf während FX/ARP/EDIT/GLO
  gehört sofort der Ebene; wartende Punch-ins, Szenen und Shape-Wechsel blinken.
- **Einheitlich:** ARP- und GLO-Ebene haben dieselbe Knopf-Reihenfolge (K1 MORPH, K2 MORPH TO, K3 ihre
  Quantisierung, K4 SWING bzw. RECALL Q) und dieselben Rumble-Schalter auf schwarz 9–11; GLO über einem eingerasteten
  PERFORM beendet es nicht mehr.
- **Schneller:** Knopf-Beschleunigung nach Drehgeschwindigkeit (×2/×3/×6), Zähler und Halbtöne eine Stufe pro
  Raste, das Tempo ohne Beschleunigung (SEL + SELECT in Zehnteln, auf GLOBAL in der zweiten Reihe), ein einzelner
  Lock lässt sich löschen (Step + REC halten + Knopf), der bearbeitete Step bleibt nach dem Loslassen 1 s auf der
  SEQ-Seite. SWING liegt nicht mehr auf der SEQ-Seite (GLOBAL, ARP gehalten).
- **Lesbar:** Popup im Band unter den Steps statt über der Reihe, Hilfe erst nach 0,6 s Ruhe; Meldungen als
  Leiste oben; hellere Hinweisfarbe; eindeutige Kurznamen; HOME zeigt die Werte von K1–K4 und die Machines mit
  Kurznamen; der SEL-Bildschirm nennt alle Kombinationen.

## Klang (Audit 2026-12-07)

Gemessen an Renders der Kits und an einzelnen Machines (4×-Referenz für Aliasing, BS.1770 für Lautheit); **nicht
abgehört** – bitte vor einem Release anhören.

- **Ausgang:** echter Limiter statt eines Waveshapers (vorher bis +1,2 dBTP mit über 1100 Überschreitungen zwischen
  den Samples, jetzt höchstens −0,4 dBTP, keine), Hochpass bei 20 Hz am Master (Gleichanteil der Kits 2–7·10⁻³ →
  ~1·10⁻⁴). Die Lautheit der Kits bleibt (−12,6 bis −14,4 LUFS).
- **GLUE** macht nicht mehr leiser (vorher −7,6 LU bei GLUE 1) und pumpt weniger (Pegelhub 4–6 dB statt 9,5 dB).
  **DRIVE** am Master bei 1: +1,5 LU, Crest 6,9 dB statt eines Rechtecks (2,9 dB).
- **Kein Gleichanteil aus den Machines:** jede Machine hat einen DC-Blocker (~8 Hz); FB STABs Schleife lässt keinen
  Gleichanteil mehr stehen (vorher −21 dBFS DC auf Spur 8).
- **Weniger Aliasing:** HATS, RIDE und COWBELL mit bandbegrenzten Rechtecken (polyBLEP), SYNC LEAD mit bandbegrenztem
  Hard-Sync (−12 … −16 dB → −38 … −45 dB), Spur- und Master-DRIVE mit doppelter Abtastrate. Kein Oszillator geht über
  die halbe Abtastrate (CHORD mit hohen Noten lief vorher über).
- **Rumble:** FB-Drive verstärkt die Schleife nicht mehr (siehe Grundbegriffe); vier statt zwei schwankende
  Hall-Leitungen, unter FREEZE alle acht, doppelte Schwankungstiefe (Klangfärbung ROOM 10,5 → 6,7 dB, FREEZE in den
  Mitten 4,0 → 1,8 dB); SIZE, CHARACTR, PREDLY, HP und TONE gleiten, statt zu springen (Klicks beim Drehen 3–6× kleiner).
- **Machines:** RES DRONE gleich laut über Q (vorher 13 dB Unterschied), FILT VOICE gleichmäßiger über FILTER und Q
  (5 statt 10 dB); RIM, SKIN, WIRE, MODAL, IMPULSE, RES PAIR, RES BASS hören auf, wenn sie verklungen sind, statt zu
  einer festen Zeit (kein abgeschnittenes Ausklingen); der Click von 909 PUNCH und der Schlag von HARD TAIL sind
  weiche Pulse statt Rechtecke.
- **Rechenzeit:** Kick-Hüllkurven ohne `exp` pro Sample, CHORDs Stimmungen pro Block, Machine-Koeffizienten nur bei
  Änderung, GRITs Pegelabgleich nur bei Änderung. Dafür kosten Limiter, Oversampling und die gleitenden Filter mehr:
  nativ insgesamt rund 12 % mehr. Die Last am Gerät ist weiter ungemessen.
- **Offen:** Nach einem quantisierten Pattern-Wechsel kommen Trigs mit negativem Microtiming auf dem ersten Step
  weiter zu spät (das Scheduling läuft einen halben Step voraus); Ratchets haben eine feste Velocity.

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
  **GRIND** (dichte Platte, gefaltet und hart geclippt, dann tief zu), **BANDS** (Hall mit Echos in drei Bändern; bis 0.9.1 hieß es ROLLER),
  **TIGHT** (kleiner Raum, kurz und pumpend). Ein Preset setzt Route, Hall, Ton, Drives, Breite und Ducking;
  Pegel, Send, Tap und Mutes bleiben.
- **ROUTE REV+MB (Mehrband-Rumble, nach Bonedo):** Der Hall plus seine Echos in drei Bändern mit eigener Zeit:
  tief (unter ~110 Hz) im Delay-Takt, Mitte (~220 Hz) in einem Drittel, hoch (über ~450 Hz) in der Hälfte – bei
  SYNC 1/8 also 1/8, 1/16-Triole, 1/16. Die Fahne rollt mit eigenem Groove. FEEDBK, FB LP und der FB-Drive gelten
  auch hier; auch bei FEEDBK 0,98 und FREEZE bleibt die Schleife stabil, und mit FB-Drive klingt sie aus (seit dem
  Klang-Audit 2026-12-07).
- **Hall-Charakter** (FX, Seite HALL): **CHARACTR** ROOM (kurze Leitungen, dunklere Wände), PLATE (sofort
  dicht, hell, lebhafter), HALL (der Hall aus 0.3). DECAY gilt in allen dreien, in ROOM höchstens 2,5 s (länger
  klingen die wenigen kurzen Leitungen als einzelne Töne). **PRE SYNC** setzt das Pre-Delay in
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
  1 s halten leert das laufende Pattern (Klänge und Längen bleiben; SEL + HOME holt es zurück; mit PRESET weitere
  CLEAR-/INIT-Aktionen, siehe CLEAR / INIT), schwarze Tasten 1–8 schalten
  die Spuren stumm (SEL: Solo), **OCT−** Recall, **SEL + OCT+** Snapshot speichern; K1 MORPH, K2 PAT Q, K3 MUTE Q,
  K4 SWING. Bilder mit Inhalt leuchten gedimmt, das laufende hell. Den SONG-Modus gibt es nicht mehr; die
  ARP-Seite heißt LIVE (Quantisierungen, Fill, Makro; PRESET blättert dort durch die Patterns).
- **Spurlänge schnell:** **SEQ halten + weiße Taste** – die Spur endet auf diesem Step (1–16); SEQ + OCT+/OCT−
  wählt die Steps 17–32, 33–48, 49–64. Jede Spur hat ihre eigene Länge (1–64): eine Spur auf 16, eine auf 15, eine
  auf 7 – Polyrhythmus. Weiter auch auf der SEQ-Seite mit K1 LENGTH.
- **Rumble auf mehreren Seiten.** FX: **RUMBLE** (SEND, DECAY, TONE, LEVEL / DUCK, LENGTH, DRIVE, SIZE) und **SPACE**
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
  die Kick bleibt immer gleich. **SWING** (GLOBAL, ARP gehalten K4) verschiebt die Off-Sechzehntel (50 % gerade, 54 % leichter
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
Ebene, solange gehalten; Loslassen ist immer sicher.** FX, ARP, EDIT und GLO werden erst zur Ebene, wenn sie 0,3 s
gehalten werden oder dabei eine Taste oder ein Knopf kommt (ein Knopf gehört dann sofort der Ebene, nie der Seite
darunter); kurz angetippt öffnen sie nur ihre Seite. Klingen beim Drücken schon Tasten (KEYS), spielt eine weitere
Taste weiter und löst keinen Punch-in aus.

**Die Tastatur hat drei Modi** (unten rechts angezeigt; die REC-LED zeigt ihn):

| Modus | Wie | Weiße und schwarze Tasten |
|---|---|---|
| **KEYS** (Start) | – | spielen die gewählte Spur chromatisch (F3–G5), OCT−/OCT+ verschieben um Oktaven (−4 … +3); SEL + Taste: mit Accent. Nichts wird geschrieben |
| **GRID** | REC antippen (REC leuchtet gedimmt); nochmal: zurück zu KEYS | weiße 1–16 die Steps (antippen = Trig an/aus; die Trigs leuchten, der Playhead ist auf einem leeren Step gedimmt, auf einem Trig dunkel), schwarze 1–8 die Spur, 9–11 SEND CUT / RETURN MUTE / FREEZE; OCT−/OCT+ blättern die Steps. Step halten + K1–K4: Lock · + PRESET: Note · + ALGO: Trig-Bedingung (wie JUNGLE OS) · + SEQ: die Werte des Steps (zweimal: ACCENT, SLIDE, COND) · + REC: seine Locks löschen, ohne Locks den ganzen Step · **+ REC halten + Knopf: nur der Lock dieses Knopfs** fällt weg. SEL + weiße Taste: Accent |
| **LIVE REC** | REC halten + PLAY (startet die Wiedergabe; REC blinkt); REC antippen oder Stop beendet | wie KEYS; jede gespielte Note wird mit Note und Accent in den nächstgelegenen Sechzehntel der Spur geschrieben (liegt er knapp vor dem Playhead, spielt er dort in diesem Durchgang nicht noch einmal) |

Die Spur wählt in KEYS **SELECT**, in GRID und in der PERFORM-Ebene auch die schwarzen Tasten 1–8 (in der PATTERN-
und der MUTE-Ebene schalten sie die Spuren stumm). In KEYS ist die Tastatur monophon pro Spur: Lässt man eine Taste
los, während eine andere noch gehalten ist, spielt die gehaltene wieder. Die Kick spielt auf jeder Taste denselben
Schlag. Auf der RUMBLE-Spur spielen die Tasten Ghost-Hits in den Rumble, zwei Oktaven tiefer gelegt: Das C in der
Mitte (5. weiße Taste) ist die Tonhöhe der Kick.

**Der Bildschirm** ist als technisches Datenblatt gestaltet (1-Bit-OLED-Optik, TONICs Pixelfonts): Weiß auf Schwarz,
Namen und Hinweise grau, Linien und Rahmen dunkelgrau; Orange ist die Signalfarbe (der Wert, der gerade gedreht wird,
Akzente, Locks), Cyan die gewählte Spur und der Playhead. Oben links der Name groß, rechts das Pattern als Kennziffer
(„P01“, ein wartendes blinkt orange) und darunter, wo die Seite steht („03>10“). Darunter die Seiten der Taste als
Reiter (die gezeigte orange unterstrichen; mehr, als passen: „<“ und „>“ an den Rändern), dann die Seite: vier Zellen,
genau die vier, die K1–K4 drehen – oben der Name, darunter der Wert (groß, wenn er passt), unten die Nummer des
Knopfs (01–04) und der Wert als Strichcode aus zehn Balken (eine Auswahl als „2/4“). Darunter links die Pegel der
acht Spuren und des Masters, rechts, was der nächste Tipp zeigt („NXT TONE“ mit ihren vier Namen, „THN HALL“; auf dem
SHAPER die Kurve), unten die 16 Steps der Spur als Zellen mit ihrer Nummer in Hex (Trig weiß, Akzent orange,
Playhead cyan, ein Step mit Locks weiß gerahmt), die Spur und das Tempo. Ein Name hat
bis zu sieben Zeichen; längere eine eigene Kurzform mit einer Bedeutung (CHARACT, PRESYNC, RETRIG, DCK LEN, SCENE Q …). Ein
gedrehter Knopf zeigt den Namen ausgeschrieben (ACCENT 1 TARGET, SCENE RECALL QUANTIZE, RUMBLE INPUT DRIVE …) und den
Wert groß im Band unter den Steps – die Seite und die Steps bleiben sichtbar; ruht
der Knopf 0,6 s, steht dort eine Zeile, was er tut. Meldungen erscheinen als Leiste über Kopfzeile und Reitern (in
den Ebenen einzeilig über der Kopfzeile). Gehaltene Knöpfe (FX, ARP, EDIT, GLO, SEL) bekommen den ganzen Bildschirm
mit dem, was die Tasten dann tun.

**HOME – die Spurübersicht.** Alle acht Spuren als Zeilen: jede Spur in ihrer festen Farbe, Nummer und Machine
(Kurzname), LEVEL als Balken, die 16 Steps des Fensters, in dem der Playhead gerade steht (Accent höher), der
Playhead darunter, ein laufender Loop als Strich vor den Steps; stumme Spuren grau und durchgestrichen, die gewählte
Spurnummer invertiert. Darunter die Werte von K1–K4: LEVEL, PAN, SEND, CRUSH der gewählten Spur; auf der
RUMBLE-Spur R SND (Send der Kick in den Rumble), R LVL (Return), TONE, DECAY. Das Tempo liegt auf keinem Knopf
einer ersten Reihe (kein versehentlicher Sprung): SEL + SELECT (Zehntel) oder GLO, Seite TEMPO (ganze BPM).

**Kopfzeile:** FRZ / CUT / RM zeigen FREEZE, SEND CUT und RETURN MUTE, ein blinkendes Q einen wartenden Mute, Recall
oder Szenen-Abruf, ein blinkendes >A / >B einen wartenden Shape-Wechsel (auch in der Kurve der SHAPER-Seite).
**SAVE blinkt**, solange das Projekt ungespeicherte Änderungen hat, schnell, wenn ein Speichern auf den Stopp wartet.

**Machine wechseln, ohne Unfall:** PRESET drehen wählt nur aus (der Name steht oben im Bild, OCT+ und OCT− blinken),
**OCT+ lädt**, OCT− behält den alten Klang; nach 4 s oder mit jeder anderen Bedienung (ein anderer Knopf, eine
Taste) verfällt die Wahl – ein späteres OCT+ ist wieder die Oktave. „---“ (Spur leer) gibt es nur mit SEL. Dasselbe
gilt auf der SHAPER-Seite für die Kurven-Presets, auf RUMBLE und SPACE für die Rumble-Presets und auf der LIVE-Seite
für das Pattern (OCT+ wechselt dorthin, nach PAT Q). Ein Laden lässt sich mit SEL + HOME zurücknehmen.

**ARP gehalten (PATTERN):** weiße 1–16 die Patterns, SEL + weiße: das laufende dorthin kopieren – auf ein Pattern mit
Steps erst beim zweiten Druck innerhalb von 2 s (die Taste blinkt schnell; SEL + HOME holt das überschriebene
zurück); **REC 1 s halten**: das laufende leeren (kürzer: nichts; PRESET bei gehaltenem REC wählt CLEAR TRACK, CLEAR
LOCKS, INIT SOUND, INIT PATTERN oder INIT ALL); schwarze 1–8 Mutes, **SEL + schwarze 1–8: Solo**
(alle anderen stumm, nach MUTE Q; nochmal: alle zurück), schwarze 9–11 die Rumble-Schalter. K1 **MORPH** – der Klang
gleitet vom jetzigen Stand zum Snapshot (stetige Werte blenden, Schalter und Auswahlen wechseln auf halbem Weg; Tempo,
Master und Live-Einstellungen bleiben). Mit SEL + OCT+ einen Snapshot speichern, wegschrauben, mit MORPH
zurückgleiten oder mit OCT− springen (OCT− nochmal, bevor er greift: zurückgenommen). K2 MORPH TO (Snapshot oder
Szene 1–4), K3 PAT Q, K4 SWING.

**GLO gehalten (MUTE · SZENEN):** weiße oder schwarze 1–8 schalten die Spuren stumm (MUTE Q), SEL + Taste Solo,
weiße 16 alle zurück, schwarze 9–11 die Rumble-Schalter; **weiße 9–12 Szene 1–4 abrufen** (RECALL Q; dieselbe Taste
nochmal oder SEL + HOME, bevor sie greift: zurückgenommen), **SEL + weiße 9–12 speichern**. Gespeicherte Szenen
leuchten, eine wartende blinkt. Die Knöpfe liegen wie in der PATTERN-Ebene: K1 MORPH, K2 MORPH TO, K3 MUTE Q,
K4 RECALL Q. Über einem eingerasteten PERFORM bleibt PERFORM mit seinen Punch-ins unter der Ebene und ist beim
Loslassen von GLO (ARP, EDIT) wieder da.

**SEL + REC: Zufall im Sweetspot** – die Parameter der Spur-Machine springen zwischen ihren jetzigen Wert und den
Grundwert plus etwas Zufall, nie in die äußeren 5 % (TUNE und GLIDE bleiben). SEL + HOME nimmt es zurück.

**Speichern und Autosave** (wie JUNGLE OS und TONIC): SAVE gestoppt speichert sofort; SAVE beim Spielen merkt sich
das Speichern für den Stopp (nochmal: zurückgenommen). Vor dem Schreiben wird die Größe geprüft: Ist das Projekt zu
groß („TOO BIG“), bleibt das zuletzt gespeicherte im Flash unangetastet. Autosave: gestoppt, 3 s keine Bedienung
(auch kein MIDI, keine gehaltene Taste), der ganze Ausgang still und etwas geändert – das Projekt wird gespeichert
(„SAVED“). Schlägt es fehl, sagt es das und versucht es erst nach der nächsten Änderung wieder (jeder Versuch
unterbricht den Ton).

**Knöpfe:** schnell gedreht bewegen sie sich weiter – unter 120 ms pro Raste doppelt, unter 70 ms dreifach, unter
30 ms sechsfach (ein DJ-Filter-Sweep in einer Handbewegung); mit SEL fein, nie beschleunigt. Auswahlen, Zähler und das
Tempo laufen immer eine Stufe pro Raste. Pegel und Sends (LEVEL, MASTER, R LEVEL, FX LEVEL, SEND, THROW, FILL SND)
laufen quadratisch: feine Schritte um 0 dB, kein toter Bereich unten. TUNE der Bass- und Synth-Machines und die
anderen Halbton-Werte (FB STAB INTERVAL, RES DRONE SPREAD, WAREHOUSE GLIDE) rasten auf Halbtönen ein (SEL: Zehntel),
damit ein Dreh in der Tonart bleibt; COUNT (BURST) und VOICING (CHORD STAB) gehen eine Stufe pro Raste.

| Knopf | Antippen: die erste Seite der Taste; nochmal: die nächste (nach der letzten wieder die erste), SEL + Knopf: die vorige (außer FX und LFO: dort ALGO); ALGO blättert durch alle Seiten der Taste; „3/10“ im Kopf zeigt, welche | Halten: Ebene, solange gehalten |
|---|---|---|
| HOME | MIX: die Werte von K1–K4 der Spur (Level, Pan, Send, Crush) | – |
| SEQ | TRACK (LENGTH, RESET, PAT SW, SPEED) → EUCLID (HITS, ROT, VARY); mit gehaltenem Step (GRID): STEP (NOTE, MICRO, RATCHET, GATE) → TRIG (ACCENT, SLIDE, COND, RAMP) → LOCK (LTRIG); nach dem Loslassen bleibt der Step noch 1 s auf der Seite | **SEQ + weiße Taste:** die Spur endet dort; SEQ + OCT+/−: Steps 17–64 |
| EDIT | SOUND (A, B, C, D: die vier Klangregler) → PLAY (TUNE, DECAY, GLIDE, ACCENT); bei der Kick SOUND 1 → SOUND 2 → LAYER; auf der Rumble-Spur GHOST → TONE → DRIVE (ihre Lock-Parameter) | **MACHINE** (halten, 300 ms oder sofort mit einer Taste): jede Machine auf ihrer Taste – weiße 1–9 und schwarze 7–8 Percussion, weiße 10–14 Bass, schwarze 1–6 Synth, schwarz 11 leer; auf der Kick weiße 1–4. Ein Druck lädt sofort („SEL+HOME UNDO“ nimmt es zurück), die gerade spielende leuchtet; K1–K4 die erste Klangreihe der neuen Machine zum Anhören |
| ENV | FILTER (CUTOFF, RESO, TYPE, DRIVE) → F-ENV (ATTACK, DECAY, AMOUNT; bei der Kick: ACCENT) → MOD ENV | – |
| LFO | LFO der Spur (RATE, WAVE, DEPTH, DEST) → SHAPER → DEPTH → SPLIT (die Duck-Kurve des Rumble, mit Kurve; PRESET wählt ein Kurven-Preset, OCT+ lädt es) | – |
| FX | RUMBLE (R SND, DECAY, TONE, R LEVEL) → BODY (DUCK, DCK LEN, GRIT, SIZE) → ROUTE → TONE → HALL (der Raum) → MACHINE (+ die eigenen Regler der Machine) → DELAY → DLY OUT → MASTER → M DRIVE; PRESET auf den Rumble-Seiten: Rumble-Preset, OCT+ lädt | **PERFORM**: weiße 1–6 die Punch-ins CUT, SLICE, THROW, BAND, REPEAT, FREEZE (ein wartender blinkt); 7 Fill; 8 Makro; 9–11 Loop 2/4/8 der gewählten Spur – alles gehalten; schwarze 1–8 Spur, 9–11 Rumble-Schalter; K1–K4 die Live-Regler: Master-DJ-Filter, R SND (Send der Kick in den Rumble), Rumble-TONE, THROW-Stärke (die Ziele der Punch-ins stehen auf der PUNCH-Seite). FX loslassen lässt alles los (auch einen Loop, der noch auf seinen Step wartet) |
| ARP | LIVE: QUANT (MUTE Q, SCENE Q, PAT Q, F.SEND) → MORPH (F.SHAPE, MACRO, MORPH, MRPH TO) → SONG (TRANSP, CHAIN, RISER); PRESET wählt ein Pattern, OCT+ wechselt | **PATTERN**: weiße 1–16 Pattern (PAT Q), SEL + weiße: das laufende dorthin kopieren (auf eins mit Steps: zweimal), REC 1 s halten: das laufende leeren (PRESET dabei: CLEAR/INIT-Menü); schwarze 1–8 Spur stumm/laut (wann: MUTE Q, sofort/Beat/Eins; nochmal vor dem Wechsel: zurückgenommen), SEL + schwarze: Solo, 9–11 Rumble-Schalter; SEL + OCT+ Snapshot speichern, OCT− Recall; K1 MORPH, K2 MORPH TO, K3 PAT Q, K4 SWING |
| GLO | GROOVE (SWING, LIFE, R LEVEL, FX LVL) → TEMPO (TEMPO, MASTER) → CLOCK → PUNCH: TARGETS → QUANT → BRAKE → ACCENT → ACC 3; PRESET auf GROOVE: Projekt-Slot | **MUTE · SZENEN**: weiße oder schwarze 1–8 Spur stumm/laut (MUTE Q), SEL + Taste Solo, weiße 16 alle zurück, schwarze 9–11 Rumble-Schalter; weiße 9–12 Szene abrufen (RECALL Q; nochmal: zurückgenommen), SEL + weiße 9–12 speichern; K1 MORPH, K2 MORPH TO, K3 MUTE Q, K4 RECALL Q |
| REC | GRID an/aus (bei LIVE REC: Aufnahme aus) | + PLAY: LIVE REC an/aus |
| SAVE · PLAY | Projekt in den Flash; beim Spielen beim nächsten Stopp (der Flash unterbricht den Ton) · Start/Stop (lässt alles los, beendet LIVE REC) | – |
| OCT− / OCT+ | KEYS: Oktave · GRID: Steps 1–16 / 17–32 … bis 64 · nach PRESET: laden / behalten | – |

**Effekte.** Jede Spur mit Klang (Kick, 3–8) hat hinter ihrer Machine eine eigene Kette, vor LEVEL, Pan und Sends
(der Fader ändert nicht, wie stark der Drive zupackt): **CUTOFF** und **TYPE** (LP24, LP12, BP, HP; ganz offen
bzw. beim HP ganz zu ist es aus und kostet nichts), dazu seit 1.0 die **F-ENV** (jeder Schlag öffnet es), **RESO** seine Resonanz (der Eingang wird mit der Resonanz etwas leiser, die Resonanz
sättigt weich statt zu clippen), **DRIVE** Sättigung (pegelkorrigiert, mit doppelter Abtastrate), **CRUSH** Bit- und
Sample-Raten-Reduktion. Alle vier sind pro Step lockbar; Filter gleiten zum neuen Wert, statt zu springen.
Der **Master** liegt hinter allem: ein Hochpass bei 20 Hz (immer: kein Gleichanteil, kein Subschall), DJ-Filter mit
Resonanz, **LOW**/**HIGH** als Shelf (±12 dB bei ca. 150 Hz / 5 kHz), **DRIVE** (bis 4-fach in die Sättigung, mit
doppelter Abtastrate; eingemessen auf einen Pegel um −3 dBFS: dichter und etwas lauter, nicht platt) und **GLUE**
(Bus-Kompressor: RMS, Schwelle −10 bis −22 dB, Ratio 1,5 bis 3, Attack 25 ms, Release 250 ms; das Make-up folgt der
mittleren Reduktion – GLUE ändert die Dynamik, nicht die Lautheit). Dahinter der **Limiter**: 1 ms Vorschau, Decke
−1 dBFS, auch die Spitzen zwischen den Samples werden erkannt (die Kits bleiben unter −0,4 dBTP). Auf Neutral
(Filter in der Mitte, alles 0) sind DJ-Filter, Shelves, DRIVE und GLUE abgeschaltet und kosten keine Rechenzeit.

**FINISH** ist der Master zum Einschalten und Vergessen: ein Schalter für die ganze Endstufe, damit der Mix
zusammenklebt und laut wird, ohne dass man Kompressor und Limiter einstellen muss. Drei Stufen hintereinander:
ein **Glue-Kompressor** nach Art eines Mischpult-Bus-Kompressors (RMS auf der Mitte; die Seitenkette ist bei 90 Hz
zweifach hochpassgefiltert, damit der Sub der Kick nicht den ganzen Mix pumpen lässt; Attack 15 ms, damit der Klick
der Kick durchkommt; Release 180 ms; das Make-up folgt der mittleren Reduktion), dann zusammen mit MASTER ein
**Push** in eine **Sättigung** mit Knie (bis zum Knie sauber, darüber rund bis −1,1 dBFS; doppelte Abtastrate), die
die Spitzen der Kick abrundet, und zuletzt der **Limiter**, der nur noch den Rest fängt.

| FINISH | Glue | Push | Kits (statt −13,5 LUFS) | Spitze zu Lautheit |
|---|---|---|---|---|
| OFF | – | – | wie vorher, bitgenau | 12–13,5 dB |
| SOFT | 1,5 : 1 ab −17 dB | +2 dB | um −12 LUFS | 10,5–12 dB |
| CLUB | 2 : 1 ab −17 dB | +4,5 dB | um −10,5 LUFS | 9–10,5 dB |
| HOT | 2 : 1 ab −18 dB | +7 dB | um −9 LUFS | 7,5–9 dB |

Ein neues Projekt und alle Kits starten mit **CLUB**. Projekte von vor 0.8 haben keine FINISH-Zeile und klingen
wie vorher (OFF). Szenen, MORPH, RECALL und Undo lassen FINISH in Ruhe. Beim Umschalten blendet die Stufe weich
über. FINISH kostet etwa 5 % mehr Rechenzeit; ECO lässt die doppelte Abtastrate weg.

| Immer | |
|---|---|
| GRID: weiße Taste halten + K1–K4 | Lock auf diesen Step (SEQ-Seite: die Werte des Steps) |
| GRID: weiße Taste halten + REC halten + K1–K4 | nur den Lock dieses Knopfs löschen |
| GRID: weiße Taste halten + PRESET / ALGO | Note des Steps / Trig-Bedingung |
| GRID: SEL + weiße Taste | Accent an/aus |
| SELECT | Spur wählen (1 KICK, 2 RUMBLE, 3–8) |
| ALGO · K1–K4 · PRESET | Seiten der Taste · ihre vier Werte · Machine der Spur wählen, OCT+ lädt (SHAPER: Kurven-Preset, RUMBLE/SPACE: Rumble-Preset, LIVE: Pattern) |
| SEL + HOME | einen wartenden Szenen-Abruf oder Recall zurücknehmen, sonst Undo / Redo des letzten zerstörenden Schritts (eine Stufe) |
| SEL + REC | Zufall im Sweetspot für den Klang der Spur (mit Undo) |
| SEL + FX | PERFORM einrasten (für beide Hände auf den Tasten); FX beendet es |
| SEL + PLAY · SEL + LFO · SEL + SELECT · SEL + Knob | Panik (Stop, alles los, Fahnen stumm) · Shape A/B (nach SH QUANT) · Tempo in Zehnteln · fein |
| TEMPO (GLO, Seite TEMPO) | ganze BPM pro Raste, nie beschleunigt; mit SEL Zehntel |
| Step halten + Knob | Lock nur, wo er wirkt: Spur-Parameter immer, Rumble-/Shaper-Parameter nur auf KICK und RUMBLE; sonst ändert der Knob den Grundwert (das Popup zeigt LOCK nur bei einem Lock). 4 Locks pro Step („LOCKS FULL“: REC löscht) |
| SEL allein | nächste Reihe / Seite der Gruppe; gehalten: alle SEL-Kombinationen auf dem Bildschirm |
| MASTER · USB-/TRS-MIDI | Lautstärke · Start/Stop; Noten 36–43 (jeder Kanal) spielen Spur 1–8 (Velocity > 100 = Accent), Note-Off schließt das Gate |

Undo hat eine Stufe: Jeder neue zerstörende Schritt ersetzt den gemerkten (eine zweite Stufe kostet 8 KB RAM, die das
FM-1 nicht frei hat).

Beim Einschalten zeigt TECHNOBOX HOME und lädt das gespeicherte Projekt, sonst das eingebaute Demo „Dry Hypnotic“.

![HOME: Spurübersicht beim Spielen, unten die Werte von K1–K4](img/fm1-home.png)

![FX gehalten: PERFORM](img/fm1-perform.png)

![ARP gehalten: PATTERN](img/fm1-song.png)

![GLO gehalten: MUTE und Szenen](img/fm1-mute.png)

![EDIT gehalten: MACHINE](img/fm1-machines.png)

![SEQ: die Spur](img/fm1-seq.png)

![FX: RUMBLE](img/fm1-rumble.png)

![FX: SPACE](img/fm1-space.png)

![Ein gedrehter Knopf in Ruhe: Wert und Hilfe unter den Steps](img/fm1-popup.png)

![LFO: SHAPER mit Kurve](img/fm1-shaper.png)

![ENV: FILTER](img/fm1-trackfx.png)

![FX, MASTER](img/fm1-master.png)

![KEYS: Spur 8 eine Oktave höher](img/fm1-keys.png)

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

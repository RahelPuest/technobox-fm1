# Feature-Matrix

Status: **gebaut** (im Code, lauffähig) · **auto** (automatisiert geprüft) · **Gerät** (auf einem FM-1 geprüft) ·
**HW-offen** (braucht das Gerät) · **offen** (noch nicht gebaut). Kein Eintrag ist „auf Gerät geprüft“: TECHNOBOX
lief bisher nur nativ, als WASM im Browser und in fm1-bases Host-Simulator. Stand 1.0.0, 2026-12-09.

Tests: `T` = tests/test_core.c, `G` = Golden-Renders (tools/check_golden.sh), `P` = Parität nativ/WASM
(tests/parity.mjs), `B` = Browser (tests/web/smoke.spec.js), `H` = Host-Simulator (tests/host/smoke.txt).

## Phase 1 – vertikaler Schnitt (abgeschlossen)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Parametermodell mit stabilen IDs, Bereichen, Texten | gebaut, auto | core/tb_params.{h,c}, web/src/constants.js (generiert) | T, B |
| 909 PUNCH (Sinus-Body, Pitch-Sweep, separater Click) | gebaut, auto | core/tb_kick.c | T, G, H |
| Kick-Send → Eingangsdrive → Hall → HP/LP → Return-Drive → Volume Shaper → Return | gebaut, auto | core/tb_rumble.c, tb_shaper.c | T, G |
| Rumble ohne Kick stumm (Rumble-Spur-Trigs nur mit GHOST 0) | auto | – | T `test_silence` |
| Ghost-Hits: Rumble-Spur-Trigs und Tasten auf RUMBLE schlagen die Kick nur in den Rumble an, nach Note gestimmt, GHOST lockbar | gebaut, auto | tb_kick.c, tb_engine.c | T `test_rumble_audit`, H, P (fx-parity) |
| Rumble-Spur stumm = Return stumm (mit MUTE Q) | gebaut, auto | tb_engine.c | T |
| Rumble-Delay 1 s (D TIME ganz, 1/2 ab 120 BPM, darunter halbiert); Freeze hält auch das Delay | gebaut, auto | tb_rumble.c | T |
| TONE-Resonanz (RESO), Shaper-Länge in Notenwerten (L SYNC), Drive ohne Pegelverlust über 18 dB | gebaut, auto | tb_rumble.c, tb_dsp.h, tb_engine.c | T, P |
| FM-1: RUMBLE-Seite als Live-Seite (R SND, DECAY, TONE, LEVEL …), HOME auf RUMBLE mit R SND/LEVEL/TONE | gebaut, auto | app.c | H |
| Rumble: Hall-Charakter ROOM/PLATE/HALL (CHARACTR), Pre-Delay in Notenwerten (PRE SYNC, halbiert wenn zu lang), Stereobreite (WIDTH) | gebaut, auto | tb_rumble.c, tb_params.c, app.c | T `test_v04`, G (HALL = 0.3-Klang unverändert), P |
| Rumble-Route REV+MB: Hall plus Echos in drei Bändern (tief Delay-Zeit, Mitte ⅓, hoch ½), Schleife bei FB 0,98 und FREEZE stabil | gebaut, auto | tb_rumble.c | T `test_v04`, G/P (kits/05-roller.tbx) |
| Rumble-Presets DARK HALL, WAREHOUSE, DUB, GRIND, ROLLER, TIGHT (PRESET + OCT+, Undo; Browser: Auswahl + Laden) | gebaut, auto | tb_engine.c, app.c, app.js | T, H, B |
| Vier Szenen pro Projekt (globale Werte + Spur-Parameter des laufenden Patterns), Abruf nach RECALL Q, gespeichert im Projekt; MORPH TO SNAP/SCENE 1–4; GLO halten: weiße 9–12 | gebaut, auto | tb_engine.c, tb_project.c, app.c, app.js | T `test_v04`, H, B |
| MODAL (4 Moden, Holz bis Metall, Schlägelhärte, Anschlagposition) und COWBELL (808-Art); in der MACHINE-Ebene schwarz 7/8; Lautheit wie die übrigen Percussion eingemessen | gebaut, auto | tb_voice.c, tb_params.c, app.c | T `test_machines`, H, G/P (kits/05-roller.tbx) |
| Lautheit pro Machine eingemessen; Accent +2,5 dB auf allen Machines; DRIVE stetig ab 0; Filter/Q mit Pegelausgleich | gebaut, auto | tb_voice.c | Sweep-Messung, T, P |
| 808-Hats (6 Oszillatoren, BP 3,44/7,1 kHz, zwei Bänder), 909-Clap-Werte für BURST, 303-Art bei PULSE BASS (24 dB, Accent-Sweep) | gebaut, auto | tb_voice.c, tb_params.c | P, Golden |
| FB STAB ohne Aufschaukeln; tote Regelbereiche korrigiert (HARD TAIL TONE, IMPULSE/RES PAIR FILTER, FM FEEDBK) | gebaut, auto | tb_voice.c, tb_kick.c, tb_params.c | T `test_live_audit` |
| SWING (war definiert, aber ohne Wirkung), LIFE (Variation pro Anschlag, nicht die Kick) | gebaut, auto | tb_engine.c | T |
| Undo/Redo (SEL + HOME): das laufende Pattern mit seinen Locks, Klang- und Effektwerte; Recall ins Herkunfts-Pattern, Tempo/Master bleiben; Auto-Snapshot beim Laden; Snapshot nur mit SEL | gebaut, auto | tb_engine.c, app.c | T, H |
| PRESET wählt nur aus, OCT+ lädt (Machine, Kurven-Preset); PERFORM-Knöpfe = Master-Filter, R SND, TONE, THROW; HOME K4 = FLTR, SEQ K4 = SWING | gebaut, auto | app.c | H |
| Knopf-Beschleunigung, quadratische Pegel-Kurven, TUNE in Halbtönen, Bass/Synth-SOUND-Reihen nach Klang geordnet; Kopfzeile FRZ/CUT/RM/Q; SAVE blinkt bei Änderungen; Kit-Wechsel im Browser fragt beim Spielen | gebaut | app.c, tb_params.c, app.js | H, B |
| Runde 2: MORPH zum Snapshot (ARP + K1), Solo (ARP + SEL + Taste), Zufall im Sweetspot (SEL + REC), Autosave, Zufalls-Trigs 25/50/75 %, FX HP, SNARE und METAL, Pegel unabhängig von der Tonhöhe, Browser-MIDI wie FM-1 | gebaut, auto | tb_engine.c, tb_voice.c, tb_project.c, app.c, app.js | T `test_round2`, H, P |
| RIDE statt TEXTURE (808-Cymbal-Bänder, Glocke, Stock, 909-LO-FI); EDIT halten = Machine-Auswahl auf den Tasten | gebaut, auto | tb_voice.c, tb_params.c, app.c | T, H, P |
| Retrig pro Spur, Tap-Tempo/Nudge, ein Fill „nächster Takt“, Mute-Gruppen, euklidischer Füller | offen | – | – |
| Dry-Mute speist Rumble weiter; Send Cut lässt ausklingen; Return Mute; Freeze hält/klingt danach ab | auto | – | T `test_feed_and_cuts` |
| 16 Steps, Transport, Tempo | gebaut, auto | core/tb_engine.c | T, B, H |
| Demo-Pattern „First Cut“ | gebaut, auto | kits/01-first-cut.tbx (eingebaut in app.c ist Dry Hypnotic) | G, P, B, H |
| Produzierbarer Web-Build (WASM im AudioWorklet, statisch, Unterpfad-fähig) | gebaut, auto | tools/build_web.sh, web/ | B (unter `/technobox/`) |
| FM-1-Firmware (Host-Simulator + `.fwsc`) | gebaut, auto | firmware/technobox/ | H; Device-Build-Checks |
| Laufen auf dem FM-1, CPU-Last, Audio-Aussetzer | **HW-offen** | – | – |

## Über Phase 1 hinaus bereits gebaut

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Kicks WAREHOUSE, INDUSTRIAL HAMMER, HARD TAIL (gemeinsame Pitch/Punch/Decay/Drive) | gebaut | core/tb_kick.c | B (Wechsel), H (Wechsel); **Klang nicht abgehört-zertifiziert** |
| Vier Routings (Reverb, Delay, D>R, R>D), wet-only | gebaut, auto | tb_rumble.c | T `test_fuzz` (alle 4) |
| Drei Drive-Slots (IN: Soft/Asym/Fold; FB: Soft/Hard/Crush; RET: Soft/Asym/Hard), Trim, DC-Blocker | gebaut, auto | tb_dsp.h, tb_rumble.c | T (Extremwerte, schnelle Wechsel, keine NaN, begrenzt) |
| Delay in ms oder Clock-Teilung, Feedback ≤ 0,98, Feedback-LP, Zeit-Glide | gebaut, auto | tb_rumble.c | T (max. Feedback 20 s begrenzt) |
| Tap FULL/BODY/TAIL, PRE/POST Kick-Drive | gebaut | tb_rumble.c `tb_rumble_tap` | B (wählbar); Klang nicht separat geprüft |
| Optionaler Post-LP hinter Return-Drive | gebaut | tb_rumble.c | – |
| Volume Shaper: A/B, ≤ 8 Punkte, Linear/Smooth/Hold, Presets DUCK/SWELL/DOUBLE/GATE/GAPS/SLICE | gebaut, auto | tb_shaper.c | T `test_shaper`, B (Editor) |
| Shaper-Modi KICK (inkl. Microtiming), CLOCK (Beat/Takt/2 Takte), STEP (Rumble-Spur) | gebaut, auto | tb_engine.c | T (Start exakt auf dem Hit-Sample) |
| Ratchet-Modus EVERY/FIRST | auto | – | T `test_ratchet_mode` |
| Depth, Shift, Shape A/B pro Step lockbar; A/B-Wechsel quantisiert (Beat/Takt) | gebaut, auto | tb_engine.c | T `test_quantized` |
| Gesplittete Depth (Tiefen/Höhen), komplementärer Split | gebaut, auto | tb_rumble.c | T: gleiche Depth = identische Summe (max. Abw. < 1e-5) |
| Step: Trig, Accent, Microtiming ±50 %, Ratchets 1–8, Bedingungen (FILL, nicht FILL, k-ter von n) | gebaut, auto | tb_engine.c | T (Zeitpunkte sample-genau) |
| Parameter-Locks (4 pro Step) inkl. Rumble-Parameter auf Kick- und Rumble-Spur | gebaut, auto | tb_engine.c | T, B, H |
| Eigene Spurlängen, 15 gegen 16, Reset nach N Takten | gebaut, auto | tb_engine.c | T (15/16-Zeitpunkte) |
| Quantisierte Mutes (sofort/Beat/Eins), Phase bleibt | gebaut, auto | tb_engine.c | T |
| Momentanes Fill | gebaut | tb_engine.c (C_FILL) | B (Taste), – (keine Fill-Assertion) |
| Projektformat (Text, versioniert), Import/Export, ungültige Importe ohne Datenverlust | gebaut, auto | core/tb_project.c | T (Roundtrip, 9 Fehlerfälle), B |
| Projekt-Wechsel quantisiert auf die nächste Eins, Fahnen laufen weiter | gebaut | tb_engine.c `load_pending` | – (keine eigene Assertion) |
| Speichern im FM-1-Flash (bis 16 Store-Objekte, Größe vor dem Schreiben geprüft) | gebaut, auto | firmware/technobox/app.c | H (`store_writes`) |
| Web: Offline-WAV-Export Takt a–b (gleiche Engine) | gebaut | web/src/app.js `renderWav` | – (manuell) |
| Web MIDI (optional, Feature Detection): Noten 36/37, Start/Stop | gebaut | web/src/app.js | – (kein MIDI im CI) |
| Lokales Speichern (localStorage) | gebaut | web/src/app.js | – |
| Event-Log (Engine) und Anzeige | gebaut, auto | tb_engine.c `log` | T |

## Phase 2/3 (0.2.0)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Percussion: RIM, SCRAPE, SKIN, WIRE, BURST, NOISE HATS (Closed/Open per Note 46, Choke), RIDE, SNARE, METAL | gebaut, auto | core/tb_voice.c, tb_params.c | T `test_machines` (jede klingt, begrenzt, keine NaN), G (Kits 02–04) |
| Bass/Synth: IMPULSE, RES PAIR, FILT VOICE, FB STAB, PULSE, FM BASS, RES BASS, CHORD STAB, FM HOOK, SYNC LEAD, RES DRONE | gebaut, auto | core/tb_voice.c | T `test_machines`; **Klang nicht abgehört-zertifiziert** |
| Machine-Wahl über das Machine-Menü (Spuren 3–8 jede, Kick nur Kicks) | gebaut, auto | tb_engine.c C_MACHINE, app.c PRESET, web Machine-Menü | T, B, H |
| Accent-Verhalten je Machine | gebaut | tb_voice.c | Pegelmessung je Machine (Entwicklung), keine Assertion je Machine |
| Slide (Glide bei weiterlaufender Hüllkurve), Gate-Länge | gebaut, auto | tb_engine.c EV_OFF, tb_voice.c | T `test_slide` |
| FX-Delay (dunkel, begrenzt) für Spuren 3–8 | gebaut | tb_engine.c | G, P |
| Accent als Modulationsquelle (3 Ziele, eigene Beträge) | gebaut, auto | tb_engine.c `tb_eff` | T |
| Punch-ins CUT, SLICE, THROW, BAND, REPEAT, FREEZE mit Zielwahl | gebaut, auto | tb_engine.c (`pi_*`) | T `test_punchins`, B (Maus, Taste), H (FM-1-Tasten) |
| Punch-in-Quantisierung (SLICE/REPEAT 1/16, Release sofort/Eins), Priorität, Overrides | gebaut, auto | tb_engine.c | T (Zeitpunkte im Event-Log) |
| Freeze + Slice, schnelle Wechsel, überlappende Tasten; Stop/Fokus/Pointer-Cancel räumen auf | auto | – | T (400 Zufallswechsel), B (blur), H (Stop) |
| Snapshot + quantisierter Recall (Pattern, Locks, Mutes, Performance-Werte), Fahnen laufen durch | gebaut, auto | tb_engine.c C_SNAP/C_RECALL | T, B, H |
| 16 Patterns pro Projekt, quantisiert, Phase erhalten oder Reset pro Spur; kopieren (mit Locks), leeren, Undo; Locks in einer Projektliste (1024, 4 pro Step), Steps 8 Byte | gebaut, auto | tb_engine.c C_PATTERN/C_PAT_COPY/C_PAT_CLEAR, `tb_lock_*` | T `test_patterns`, B, H |
| PATTERN-Ebene (ARP gehalten: weiße 1–16, SEL kopiert, REC leert, schwarze Mutes, OCT Snapshot/Recall); kein SONG-Modus | gebaut, auto | app.c | H |
| Spurlänge per SEQ + weiße Taste (SEQ + OCT: bis 64) | gebaut, auto | app.c | H |
| Projekt im Flash in bis zu 16 Objekten (61 KB), gestückelt geschrieben und gelesen, ungenutzte Patterns weggelassen | gebaut, auto; **am Gerät ungetestet** | app.c, tb_project.c `*_chunks` | T (Stücke, defektes Stück abgewiesen) |
| Rumble-Hall: 8 Leitungen (int16), Hadamard, 4 Eingangs-Allpässe, 2 modulierte Leitungen (gegen metallisches Klingeln) | gebaut, auto | tb_rumble.c | T, G, P |
| Rumble-Bedienung auf zwei Seiten (RUMBLE, SPACE); Rest im Projekt / Studio EXPERT | gebaut, auto | app.c, web/src/app.js | H, B |
| Rumble nach den Tutorials: Hall → GRIT (9 dB Vorlauf, pegelgleich) → TONE 24 dB → Shaper; WIDTH stereo über ~150 Hz, Bass mono; Route REV+DLY | gebaut, auto; **nicht angehört** | tb_rumble.c | T `test_rumble_tutorials`, G, P |
| MUTE-Ebene (GLO gehalten) | gebaut, auto | app.c | H |
| Kurzbeschreibung jedes Parameters im Regler-Popup | gebaut, auto | firmware/technobox/help.h | H |
| Temporäre Spur-Loops 2/4/8 mit Rückkehr zur Hintergrundposition | gebaut, auto | tb_engine.c C_LOOP | T, H |
| Fill: Trigs + Overrides (Send, Shape) | gebaut, auto | tb_engine.c | T |
| Übergangsmakro (Rumble dünner, Hats offen, Synth-Delay), gleitet zurück | gebaut, auto | tb_engine.c | T |
| Demo-Kits: Dry Hypnotic (Scrape, Rim 15/16, Skin über 4 Takte), Industrial/FM, Freeze + Slice | gebaut, auto | kits/02–04 | G, P, T (Parse) |
| 8-Takt-Demo (Doppelpuls jeden 2. Takt, Send Cut, Freeze + Slice im Break, Recall auf der Eins) | auto | kits/04, T `test_demo8` | T (Event-Script) |
| FM-1: 8 Spuren, Noten, Slide, Micro, Bedingungen, 15 Seiten + HOME | gebaut, auto | firmware/technobox/app.c | H (60+ Checks), Device-Build |
| FM-1-Bedienung nach JUNGLE OS / TONIC: Antippen = Seite, Halten = Ebene (FX: PERFORM, ARP: PATTERN, EDIT: MACHINE; REC: GRID, REC+PLAY: LIVE REC), SEL-Kombinationen, Hilfestreifen, K-Felder | gebaut, auto | firmware/technobox/app.c | H (Ebenen, Tap gegen Halten, Loslassen lässt alles los) |
| Bildschirm im TONIC-Stil (1-Bit-OLED-Bild, TONIC-Fonts, Kopf/Reiter/Meter/Wertkästen/Steps, Knob-Popup, Ebenen-Screens) | gebaut, auto | firmware/technobox/oled.c, app.c `o_*` | H (Screenshots), Device-Build (Pool 298/344 KB) |
| Spur-Effekte FLTR (DJ LP/HP), RESO, DRIVE, CRUSH auf Kick und Spuren 3–8, lockbar | gebaut, auto | core/tb_engine.c `tfx_*`, TP_FLT..TP_CRUSH | T `test_effects`, P (`tests/fx-parity.tbx`), H; neutral = Bypass (G unverändert) |
| Master-Bus: DJ-Filter, Resonanz, LOW/HIGH-Shelf, DRIVE, GLUE-Kompressor | gebaut, auto | core/tb_engine.c, MS_* | T, P, H, B (Regler) |
| Seitenknopf nochmal = nächste Reihe, dann nächste Seite (wie TONIC) | gebaut, auto | app.c `group_tap` | H |
| Tastatur KEYS (chromatisch, Oktave, Gate), GRID (REC), LIVE REC (REC + PLAY) in den nächsten Sechzehntel ohne Doppel-Trig | gebaut, auto | tb_engine.c C_NOTE_ON/OFF, C_REC_NOTE; app.c `key_play` | T `test_live`, H |
| FX/ARP: Antippen = Seite, Ebene erst nach 0,3 s Halten oder mit einer Taste | gebaut, auto | app.c `lay_pend` | H |
| Audit 2026-11-26 (Bedienung): Locks nur wo sie wirken, LOCKS FULL, Step löschen (Step + REC), Pattern kopieren (ARP + SEL + weiße Taste), MUTE Q, Tempo in ganzen BPM, SAVE nur gestoppt, MIDI-Note-Off und MIDI im Hauptloop, Panik über die Queue, monophone Tastatur mit Rückkehr zur gehaltenen Taste | gebaut, auto | app.c, tb_engine.c C_PANIC/C_PAT_COPY | T, H |
| HOME: Spurübersicht (alle 8 Spuren: Art, Machine, Pegel, Steps, Playhead, Länge, Loop, Mute) | gebaut, auto | app.c `o_home` | H (Screenshot `home.png`/`playing.png`) |
| SEQ-Seite: Spurlänge, Reset, Pattern-Wechselverhalten; Step-Werte inkl. Gate und Trig-Bedingung am Gerät | gebaut, auto | app.c `q_turn` | H |
| FM-1-Emulator mit echtem Panel (fm1-base) | gebaut | `make serve-emu` | Playwright-Screenshot (manuell) |

## Audit 2026-12-07 (Bedienung und Klang)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Limiter mit 1 ms Vorschau und True-Peak-Erkennung (−1 dBFS), Master-Hochpass 20 Hz | gebaut, auto | tb_engine.c | T `test_audit_1207`, G, Messung (Kits ≤ −0,4 dBTP) |
| GLUE neu (RMS, Make-up nach mittlerer Reduktion), Master-DRIVE eingemessen, beide Drives mit 2× Oversampling; Spur-Effekte vor LEVEL; DJ-Filter mit Resonanz-Ausgleich und gleitenden Koeffizienten | gebaut, auto | tb_engine.c, tb_dsp.h | G, Messung |
| DC-Blocker in jeder Machine, FB STAB ohne DC in der Schleife; polyBLEP für HATS/RIDE/COWBELL, bandbegrenzter SYNC LEAD, kein Oszillator über Nyquist; RES DRONE/FILT VOICE pegelgleich; Resonatoren enden nach Pegel | gebaut, auto | tb_voice.c | T `test_audit_1207`, Fuzz, Messung |
| Rumble: FB-Drive verstärkt die Schleife nie, 4 (FREEZE: 8) modulierte Leitungen, SIZE/CHARACTR/Pre-Delay/Filter gleiten, ROOM-DECAY ≤ 2,5 s | gebaut, auto | tb_rumble.c | T `test_audit_1207`, G, Messung |
| Pattern-Kopie rückgängig (Ziel-Pattern), wartende Szene/Recall zurücknehmbar (nochmal oder Undo) | gebaut, auto | tb_engine.c, app.c | T `test_audit_1207`, H |
| FM-1-Bedienung: sichere Kopie/Leeren, Speichern mit Größenprüfung, Autosave-Bedingungen, PRESET-Auswahl sichtbar und abbrechbar, einheitliche Ebenen, Beschleunigung, Tempo fein, Lock einzeln löschen, Popup/Meldungen, Kurznamen, LEDs | gebaut, auto | app.c, oled.c, help.h | H |
| Hörprüfung der Klangänderungen | **offen** | – | gemessen, nicht abgehört |
| Browser-Build (WASM) und Device-Paket mit diesem Stand | **offen** | release/site, `.fwsc` | braucht Emscripten bzw. Docker; `release/site` hat noch den Klang von 0.4.0 |

## 0.5.0 (2026-12-07)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| MIDI-Clock ein (Tempo, Phase, Start/Continue/Stop, SPP) und aus (F8/FA/FC) | gebaut, auto | tb_engine.c `clock_tick`, app.c `input`/`app_render` | T `test_v05`, H |
| Pattern-Kette (8 Glieder, 1–64 Takte) | gebaut, auto | tb_engine.c `chain_bar`, app.c `chain_add` | T, H |
| Motion Recording (8 Spuren × 64 Steps, interpoliert) | gebaut, auto | tb_engine.c `mot_*`, app.c `turn_param` | T, H |
| Kick-Ducking pro Spur und FX-Delay | gebaut, auto | tb_engine.c | T |
| Ratchet-Rampen, Bedingungen PRE/NOT PRE, Transpose | gebaut, auto | tb_engine.c `fire`, `cond_ok` | T |
| Parallel-Drive (D MIX), Kick-Layer, Riser, Tape Stop | gebaut, auto | tb_engine.c | T, H (Tape) |
| Spur rotieren/umdrehen, mehrstufiges Undo/Redo (10 KB) | gebaut, auto | tb_engine.c `trk_shift`, `uh_*` | T, H |
| Projekt-Slots 1–4 | gebaut, auto | app.c `slot_switch`, app.h | H (mit Reboot) |
| CPU-Schutz (ECO 0–2) | gebaut | tb_engine.c, tb_rumble.c, app.c `cpu_guard` | T (Pegel); Lastgrenzen brauchen das Gerät |
| 0.5.0 auf dem Gerät, im Browser (WASM, `constants.js`) | **offen** | – | nicht geflasht, Site nicht neu gebaut |

## 0.6.0 (2026-12-07)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Kicks BOOM, DISTORTED, FM KICK, LOFI, ANALOG DRIFT | gebaut, auto | core/tb_kick.c | T `test_v06`, H |
| CLAP, TOM, REESE, SUB BOOM, ACID (Ladder, 2× Oversampling), HOOVER; Pegel auf ihre Gruppe eingemessen | gebaut, auto | core/tb_voice.c | T `test_machines`, `test_v06`, H |
| Rumble als Machines: HALL, ROLLER, RESONATOR, DUB TAPE, SMEAR (teilen die Puffer, +464 B Engine) | gebaut, auto | core/tb_rumble.c, tb_engine.c | T `test_v06`, G (HALL unverändert), H |
| EDIT-Ebene mit zweiter Seite (OCT+/−), Rumble-Machine-Wahl auf der Rumble-Spur | gebaut, auto | app.c | H |
| Hörprüfung der neuen Machines | **offen** | – | gemessen (Pegel, Tonhöhe, Stabilität), nicht abgehört |
| CLEAR / INIT (ARP + REC, PRESET wählt): CLEAR PATTERN/TRACK/LOCKS, INIT SOUND/PATTERN/ALL; Undo, INIT ALL über den Slot zurück | gebaut, auto | tb_engine.c (C_TRK_CLEAR, C_TRK_INIT, C_PAT_INIT), app.c, web/ | T `test_clear_init`, H |

## 1.0.0 (2026-12-09)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Machines der Spuren 3–8: vier Klangregler (A–D) + PLAY (TUNE/PITCH, DECAY, GLIDE) + F-ENV AMOUNT; Kick und Rumble unverändert | gebaut, auto | tb_params.c MACH, tb_voice.c sounds() | T `test_v10` (jedes Ende jedes Reglers klingt, begrenzt, ±9 dB), G, P |
| Pegelausgleich über den Regelweg (SWEET, gemessen, 0,8 zurückgenommen) | gebaut, auto | core/tb_sweet.h, tools/machine_sweep.c (`make sweep-gen`) | `make sweep` (0 NaN) |
| Spurfilter CUTOFF + TYPE (LP24, LP12, BP, HP) mit F-ENV (ATTACK, DECAY, AMOUNT, Accent); aus, wenn offen | gebaut, auto | tb_engine.c tfx_block/tfx_tick | T `test_v10`, `ft_scene`, G |
| Voicing: jede Machine bringt ihr Filter mit; eigene Filter von PULSE, CHORD, REESE, SYNC, HOOVER entfallen; Projektdatei schreibt nur Abweichungen | gebaut, auto | tb_params.c MVOICING, tb_machine_apply | T (Round-Trip), G |
| ACID in die 303 aufgegangen (WAVE, ACCENT, DIST, DELAY; Ladder nimmt CUTOFF/RESO/F-ENV DECAY der Spur) | gebaut, auto | tb_voice.c M_TB303 | T `test_09`, `test_v10` |
| LFO-/ENV-Ziel TUNE (Vibrato, Pitch-Knick), CUTOFF statt FLTR | gebaut, auto | tb_voice.c tb_voice_params | T `test_v10` |
| Seiten SOUND/PLAY, FILTER/F-ENV/MOD ENV, Bilder vz_filter, vz_fenv; Studio mit denselben Reglern | gebaut, auto | app.c, web/src/app.js | H (Screenshots), P |
| Kits neu abgestimmt (Spurfilter, F-ENV in Roller, Industrial, Acid Duck) | gebaut | kits/*.tbx, demo_kit.h | G |
| Hörprüfung der neuen Regler und Kits | **offen** | – | gemessen (Pegel, Begrenzung), nicht abgehört |

## 0.9.2 (2026-12-09)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| MOD ENV pro Spur (ATTACK, DECAY, DEPTH, DEST), startet bei jedem Schlag, steigt vom aktuellen Wert | gebaut, auto | tb_engine.c lfo_update, EV_TRIG, tb_eff | T `test_mod`, G |
| LFO-/ENV-Ziele: DUCK, ACCENT, R TONE, R DECAY, R LEVEL, SH DEPTH, DLY FB, DLY LVL, M FLTR (Song-Ziele entlang des Reglers) | gebaut, auto | tb_params.c tb_mod_global, tb_engine.c gmod | T `test_mod`, G |
| Auswahl-Regler einer Spur schalten pro Rastung weiter (vorher stehen geblieben) | behoben | app.c | H |
| Rumble-Presets setzen ihre Machine; 8 neue (je 2 für ROLLER, RESONATOR, DUB TAPE, SMEAR); PRESET auf der RUMBLE-Spur | gebaut, auto | tb_engine.c RPRESET, app.c | T (jedes Preset klingt, begrenzt; setzt seine Machine), H |
| Engere Regelwege: DECAY, TONE, HP, PRE DRV, GRIT, FB AMT | gebaut, auto | tb_params.c | G (Kits unverändert) |
| Hörprüfung der neuen Rumble-Presets | **offen** | – | gemessen (Pegel, Begrenzung), nicht abgehört |

## 0.9.1 (2026-12-09)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Bild unter der Seite: Notenrolle, Hüllkurve der Spur/des Rumble/des Masters (mittlerer Pegel über einen Takt), Filterkurve, LFO-Welle, Duck-Kurve, Echos | gebaut, auto | app.c o_viz, tb_engine.c scope_pk | H (Screenshots), G (Klang unverändert), P |

## 0.9.0 (2026-12-08)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| 303-Machine (TUNE, CUTOFF, RESO, ENV MOD, DECAY, ACCENT mit Akzent-Kondensator, Slide fest 60 ms, DIST, DELAY-Send) | gebaut, auto | tb_voice.c M_TB303, tb_params.c, tb_engine.c | T `test_09` (klingt, Extremwerte begrenzt, Send), P |
| 303-Linie (C_ACID: Seed, Skala, Dichte), SEQ-Reiter 303, KEYS: TRIG/ACCENT/SLIDE | gebaut, auto | tb_engine.c trk_acid, app.c, web/ | T `test_09` (Seed wiederholbar), H |
| DUCK pro Spur gegen KICK oder 1/16, 1/8, 1/4, 1/2; RETURN; LFO-Reiter DUCK | gebaut, auto | tb_engine.c, tb_params.c (dk_src, dk_rel), app.c, web/ | T `test_09`, G (KICK bitgleich wie bisher), H |
| Notenlänge bis 16 Steps (Gate 201–214); ein Gate-Ende schließt nur die eigene Note | gebaut, auto | tb_engine.h tb_gate_steps, sched_trigs, EV_OFF | T `test_09`, G |
| Layout: größere Zellen, Reiter mittig, NXT/THN entfernt | gebaut, auto | app.c | H (Screenshots) |
| Acid-Demo (Slot 2 leer; kits/06-acid-duck.tbx) | gebaut, auto | tools/gen_demo.py, app.c | G, H |
| Hörprüfung 303, Duck-Quellen | **offen** | – | gemessen (Pegel, Begrenzung), nicht abgehört |

## 0.8.0 (2026-12-08)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| Bedienung: eine Seite = K1–K4, die Seiten einer Taste als Reiter, „NXT/THN“ unter der Seite, ausgeschriebene Namen im Popup | gebaut, auto | app.c, help.h | H |
| Bildschirm als Datenblatt (Weiß/Grau, Orange als Signal, Cyan für Auswahl; Zellen mit Knopfnummer und Strichcode, Hex-Steps) | gebaut, auto | oled.c, app.c | H (Screenshots) |
| FINISH: Glue-Kompressor, Knie-Clip mit doppelter Abtastrate, Limiter; OFF/SOFT/CLUB/HOT; neue Projekte und Kits CLUB | gebaut, auto | tb_engine.c, tb_dsp.h, tb_params.c | T `test_finish`, G (OFF bitgleich), P |
| Gerätepaket in der CI (Toolchain + drei SDK-Dateien per SHA-256) | gebaut, auto | .github/workflows/ci.yml | CI-Paket bitgleich mit dem lokalen |
| Hörprüfung FINISH | **offen** | – | gemessen (LUFS, True Peak, Reduktion), nicht abgehört |

## 0.7.0 (2026-12-07)

| Feature | Status | Pfad | Verifikation |
|---|---|---|---|
| EUCLID (Treffer, Rotation) auf der SEQ-Seite, Reihe 2; eine Geste = ein Undo | gebaut, auto | tb_engine.c C_EUCLID, app.c | T `test_seq07`, H |
| Spur kopieren / einfügen (CLEAR/INIT-Menü: COPY TRACK, PASTE TRACK); gleiche Art ganz, sonst nur Steps | gebaut, auto | tb_engine.c C_TRK_PASTE, app.c | T `test_seq07`, H |
| Spur-Geschwindigkeit 1/4×, 1/2×, 3/4×, 1×, 3/2×, 2× (Track-Flags, `trk … x2`) | gebaut, auto | tb_engine.c sched_trigs, tb_project.c | T `test_seq07` (sample-genau), G (1× unverändert), H |
| VARY (Mutate): Akzente, Noten (Oktave/Quinte/Quarte), Ratchets, Trigs, Microtiming | gebaut, auto | tb_engine.c C_MUTATE | T `test_seq07`, H |
| Lock-Trigs: Step ohne Ton, seine Locks gelten ab dort (`st … lt`) | gebaut, auto | tb_engine.c EV_LOCKS | T `test_seq07` |
| LFO pro Spur (RATE in Notenwerten, 6 Wellen, DEPTH lockbar, Ziel: jeder Spur-Parameter); TRACK FX, Reihe 3 | gebaut, auto | tb_engine.c lfo_update, tb_eff | T `test_seq07`, G |
| ACCENT-Tiefe pro Spur (1 = wie bisher), lockbar | gebaut, auto | tb_voice.c accv, tb_engine.c fire | T `test_seq07` (0: Akzent = ohne), G |
| Eigene Regler der Rumble-Machines: ROLLER WAVE/SUB, RESONATOR DETUNE, DUB TAPE FLUTTER, SMEAR REVERSE; RUMBLE-Seite 3 MACHINE blendet Ungenutztes aus | gebaut, auto | tb_rumble.c, app.c, web/ | T `test_seq07`, G (Grundwerte = 0.6), H |
| Speicher: +3,4 KB Projekt im Pool; OLED-Bildpuffer (7,2 KB) dafür vom Pool in .bss; Undo-Puffer 12 KB | gebaut | oled.c, tb_engine.h | Device-Build: Pool 331/344 KB, .bss 94/96 KB |
| Hörprüfung LFO, Speed, Rumble-Regler | **offen** | – | gemessen, nicht abgehört |

## Offen

| Feature | Hinweis |
|---|---|
| Mehrstufiges Undo | eine Stufe: ein Snapshot belegt 8 KB, im Pool sind nach dem Audit rund 11 KB frei |
| REPEAT in Stereo, länger als 250 ms | Pufferbudget des FM-1; 1/8 unter 120 BPM wird halbiert |
| FX-Delay länger als 400 ms | dto.; längere synchrone Zeiten werden halbiert |
| Pattern-/Recall-Wechsel: Trigs mit negativem Microtiming des ersten Steps kommen noch aus dem alten Pattern bzw. zu spät | dokumentierte Kante (Scheduling ½ Step voraus) |
| Ratchets mit Velocity-Verlauf | Ratchets spielen mit fester Velocity 0,85 |
| Master-DRIVE als Parallel-Mix | ein eigener Regler fehlt (Parameter, Seite, Projektformat) |
| Hörprüfung und Feintuning aller Machines und Effekte | braucht Ohren, nicht Tests; CPU-Last der Effekte auf dem Gerät ungemessen |
| Release-Artefakte mit Prüfsummen, Update/Rollback am Gerät verifiziert | **HW-offen** |
| CPU-/RAM-Messung am Gerät, Polyphonie-/Effektbudgets | **HW-offen** (8 Stimmen + Hall + 2 Delays ungemessen; nativ seit dem Audit ~12 % mehr Rechenzeit) |

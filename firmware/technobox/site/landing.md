# TECHNOBOX

TECHNOBOX ist eine Berlin-Techno-Groovebox für das M-VAVE FM-1. Vier synthetisierte Kick-Machines speisen die **Rumble Machine**: Hall, Delay, drei Drive-Stufen und Filter formen aus dem Kick-Schlag die tiefe Fahne. Dazu kommen ein frei zeichenbarer **Volume Shaper**, sechs Machine-Spuren (Percussion wie RIDE, METAL, SNARE, MODAL, COWBELL, dazu Bass und Synth) und ein sample-genauer Step-Sequencer mit Locks, Microtiming, Ratchets, Wahrscheinlichkeit und freien Spurlängen. Für live gibt es 16 Patterns pro Projekt (ARP halten: die Patterns auf den weißen Tasten), eine Punch-in-Bank, Snapshot und Recall, vier Szenen, MORPH, Undo und die Machine-Auswahl beim Halten von EDIT.

Neu in 0.4: ein Rumble nach den Techno-Tutorials (Hall, dann GRIT, dann ein steiler 24-dB-Tiefpass; oben stereo, unten mono), sechs Rumble-Presets (DARK HALL, WAREHOUSE, DUB, GRIND, ROLLER, TIGHT), ein Mehrband-Rumble mit Echos in drei Bändern, Hall-Charakter ROOM/PLATE/HALL und Pre-Delay in Notenwerten, vier Szenen pro Projekt mit MORPH zwischen ihnen, GLO halten als Mute- und Szenen-Ebene und zwei neue Percussion-Machines: MODAL (Holz bis Metall) und COWBELL.

Neu in 0.3: 16 Patterns statt A/B, Spurlänge mit SEQ + Taste für Polyrhythmen, ein dichterer Rumble-Hall ohne metallisches Klingeln und zu jedem Regler eine kurze Erklärung im Bild.

Version {{VERSION}}. **Noch nie auf einem echten FM-1 getestet.** Getestet ist TECHNOBOX nur in Software: Engine-Checks, Golden-Renders, Native/WASM-Parität, der Host-Simulator von fm1-base und der FM-1-Emulator, der die echte Firmware-Datei ausführt. Die Installation erfolgt auf eigenes Risiko. Der Installer kann die Original-Firmware von M-VAVE wieder aufspielen. Sichere vorher deine Daten.

- [Im Browser ausprobieren](emu/): dieselbe Firmware, die das FM-1 ausführt, im FM-1-Panel, mit Ton und Web MIDI. Ohne FM-1.
- [Studio-Ansicht](studio/): dieselbe Engine mit allen Reglern, Step-Raster und Shaper-Editor auf einer Seite, mit Import/Export von `.tbx`-Projekten.
- [Anleitung](manual/): jede Seite, jede Taste, jeder Regler.
- [Installieren](install/): aus Chrome oder Edge, das FM-1 per USB angeschlossen.
- [{{PKG}} herunterladen](firmware/{{PKG}}): für den Kommandozeilen-Installer, `python3 base/tools/fm1_install.py {{PKG}}`.
- Frühere Versionen: [0.3.0](firmware/technobox-0.3.0.fwsc) (16 Patterns, der Rumble vor den Tutorials), [0.2.0](firmware/technobox-0.2.0.fwsc) (Pattern A/B, die Rumble auf fünf Seiten).
- [Quellcode auf GitHub](https://github.com/RahelPuest/technobox-fm1).

Gebaut auf fm1-base und felucca-bsp (MPL-2.0). TECHNOBOX steht unter MPL-2.0. Es ist nicht mit M-VAVE verbunden und wird nicht von M-VAVE unterstützt; M-VAVE und FM-1 sind Marken ihrer Inhaber.

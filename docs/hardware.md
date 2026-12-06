# FM-1: Hardware-Fakten für TECHNOBOX

Stand 2026-11-26. **Gerät: M-VAVE FM-1** (Synthesizer-Groovebox, JieLi AC791N). „FM1“ im Auftrag wurde so
aufgelöst, weil das Arbeitsverzeichnis neben drei FM-1-Projekten desselben Autors liegt (`../jungle_os`,
`../tonic-fm1`, `../digitone`), die alle auf fm1-base für das M-VAVE FM-1 bauen. Eine **Hardware-Revision** ist
nirgends belegt (siehe offene Punkte).

Kennzeichnung: **VERIFIZIERT** = im Quellcode gelesen oder durch unseren Build gemessen · **BERICHTET** = README,
Kommentar oder Messung anderer, hier nicht nachgeprüft · **UNBEKANNT** = keine Quelle klärt es.

Quellen: fm1-base `b0976f2` (Submodul `base/`, MPL-2.0) mit felucca-bsp `5b0879b` (`base/bsp/`); die
Hardware-Recherche von JUNGLE OS (`../jungle_os/docs/research/hardware.md`, 2026-11-10); unser eigener
Device-Build (unten). Herstellerseitig gibt es kein offenes SDK für Dritte: M-VAVEs `fm1_open` ist GPL-3.0 mit
einer proprietären `libfm1_engine.a` (docs/references.md) und wird nicht verwendet.

## Prozessor, Speicher, Audio

| Fakt | Wert | Status | Beleg |
|---|---|---|---|
| SoC | JieLi AC791N-Familie (AC7911B), pi32v2, 2 Kerne, Single-Precision-FPU | BERICHTET (Platinenaufdruck); Doppelkern VERIFIZIERT im BSP | jungle_os hardware.md |
| CPU-Takt | 240 oder 360 MHz – Quellen widersprechen sich, nie am Gerät gemessen | **UNBEKANNT** | `base/include/plat.h` (`plat_cpu_khz`) |
| Kein `double` | Build lehnt Soft-Double-Routinen ab | VERIFIZIERT (unser Build: „no soft-double routines“) | `base/tools/build.py` |
| SRAM | 512 KiB intern; fm1-base: RAM-Code 32 KiB, `.data/.bss` 96 KiB, Pool 336 KiB (344 064 B) | VERIFIZIERT | `base/device/app.ld`, Build-Ausgabe |
| Flash | 1 MiB SPI-NOR, XIP; Erase/Write stoppt XIP kurz (Audio setzt aus) | VERIFIZIERT | `plat.h` |
| Datenbereich | 0x97000..0xDFFFF, Store-Objekte ≤ 3 840 B, A/B-Sektorpaare | VERIFIZIERT | `plat.h` `PLAT_DATA_LO/HI`, `PLAT_STORE_MAX` |
| Audio | I2S zu externem Codec, 24 bit links-bündig, Stereo | VERIFIZIERT | `base/bsp/boards/fm1/fm1_audio.h` |
| Abtastrate | 24 MHz / 544 = **44 117,647 Hz** | VERIFIZIERT | `fm1_audio.h` Z. 7, 54 |
| Codec-Typ | nicht identifiziert | UNBEKANNT | – |
| Audioeingang | keiner (nur USB-Audio vom Rechner) | VERIFIZIERT | fm1-base README „Optional parts“ |
| Render-Vertrag | `app_render(int32 *lr, n, master_q12)` im Audio-Interrupt | VERIFIZIERT | `plat.h`, `base/template/app.h` |

## Bedienelemente, Display, Anschlüsse

| Fakt | Wert | Status | Beleg |
|---|---|---|---|
| Tasten | 14: FX, SEL, ENV, LFO, EDIT, GLO, HOME, SAVE, ARP, SEQ, PLAY, REC, OCT-, OCT+ (alle mit LED) | VERIFIZIERT | `plat.h` `B_*` |
| Encoder | 7 gerastert, **ohne Druckfunktion**: SELECT, ALGO, PRESET, K1..K4 | VERIFIZIERT | `plat.h` `EN_*` |
| Klaviatur | 27 Tasten (F3..G5), 16 weiß, 11 schwarz, je eine LED | VERIFIZIERT | `plat.h` `NKEYS`, `PLAT_WHITE_KEYS` |
| MASTER | Poti 0..4096, als Gain an den Render | VERIFIZIERT | `plat.h` |
| Display | 240×240 ST7789-Klasse, RGB565, SPI | VERIFIZIERT (Code) | `base/device/lcd.c` |
| USB | USB-C Full-Speed Device: USB-MIDI in/out, USB-Audio | VERIFIZIERT | `plat.h` |
| TRS-MIDI | nur Eingang (31 250 Baud), keine MIDI-Out-Buchse | VERIFIZIERT | `plat.h` |
| Keine Pads, kein 16er-Step-Raster | Steps liegen bei TECHNOBOX auf den 16 weißen Tasten | VERIFIZIERT | – |

## Toolchain, Bootloader, Update, Wiederherstellung

| Fakt | Status | Beleg |
|---|---|---|
| Toolchain: JieLi pi32v2 (Linux x86-64, auf macOS per Docker), `base/tools/get_toolchain.sh`; drei Apache-2.0-Dateien aus dem AC79-SDK pro Paket | VERIFIZIERT (lokal: `jieli-linux-toolchains-20260730.1`, SDK `AC79NN_SDK_V1.2.1_2023-12-13`) | `../jungle_os/docs/development/setup.md`, unser Build |
| Paketformat `.fwsc`, Installation über USB-MIDI-SysEx (`base/tools/fm1_install.py` oder fm1-bases Web-Installer) | BERICHTET (andere fm1-base-Firmwares wurden so installiert; TECHNOBOX **nicht**) | fm1-base README |
| Der Update-Loader schreibt nur den App-Bereich 0x04000..0x92FFF; Boot-Kopf, Kalibrierung, Key bleiben | VERIFIZIERT (Loader-Quelltext laut jungle_os-Recherche) | felucca-bsp `loader/ldr_core.c` |
| Soft-UBOOT-Einstieg per SysEx `F0 22 24 35 7D F7` | VERIFIZIERT (Code, laut jungle_os) | felucca-bsp `chip/usb.c` |
| Rückweg: M-VAVEs eigenes Paket (z. B. `FM-1_015.fwsc`) auf demselben Weg | BERICHTET | jungle_os install-and-recovery.md |

## Gemessen an unserem Build (Device-Paket, nicht am Gerät)

`firmware/technobox/build/technobox.fwsc`, 614 938 B, Identität **FM-1_8700**:
Stand 0.4.0 (dazu vier Szenen im Projekt, Mehrband-Route, MODAL und COWBELL): Image 231 788 B; RAM-Code 4 964 / 32 768 B; `.data+.bss` 82 012 / 98 304 B; **Pool 329 072 / 344 064 B**. Die Rechenlast am Gerät ist nicht gemessen; REV+MB kostet drei Filter und drei Lesezugriffe pro Sample mehr als REVERB.

Stand 0.3.0 zum Vergleich (16 Patterns, Projekt in 16 Flash-Objekten ab 0x97000 je 0x2000, FX-Delay-Puffer in `.bss`): Image 223 448 B; RAM-Code 4 964 / 32 768 B; `.data+.bss` 81 980 / 98 304 B; **Pool 325 464 / 344 064 B**.

Stand 0.2.0 (TONIC-Bildschirm): Image 180 092 B; RAM-Code 4 964 / 32 768 B; `.data+.bss` 86 224 / 98 304 B; **Pool 297 728 / 344 064 B** (Canvas auf 240 × 64 verkleinert wie bei TONIC; das 1-Bit-Bild belegt 7,2 KB Pool + 1,8 KB `.bss`).
Stand nach dem Rumble-Audit (2026-11-27): Image 190 396 B; `.data+.bss` 86 816 / 98 304 B; **Pool 320 604 / 344 064 B**
(+22 KB: das Rumble-Delay reicht jetzt 1 s statt 750 ms).
Die Engine liegt im Pool (Puffer auf 44 118 Hz bemessen: Rumble mit int16-Pre-Delay und 1-s-Delay, sechs Stimmen,
FX-Delay 400 ms, Repeat 250 ms); Staging-Kopie und Snapshot liegen in `.bss`.
Alle fm1-base-Prüfungen grün: kein Soft-Double, keine fehleranfällige 64-bit-Multiplikation, Registerzugriff nur
über felucca-bsp, RAM-Code ohne Aufrufe.

**Konsequenz:** ~23 KB Pool und ~11 KB `.bss` sind frei. Mehr Puffer (Stereo-Repeat, längere Delays) gehen nur gegen
andere Puffer oder kompaktere Patterns.

## Offene Punkte (hardwarebedingt)

1. **Revision / Flash-Chip** des Zielgeräts: welches Gerät liegt vor? (fm1-base kennt P25Q80H, UC25HQ80.)
2. **CPU-Takt und reale Last**: `plat_cpu_pct` auf dem Gerät ablesen (Header-Anzeige noch nicht eingebaut).
   Polyphonie- und Effektbudgets sind erst danach festzulegen.
3. **Installation und Rückweg** auf genau diesem Gerät: noch nie ausgeführt. Kein Flashen ohne ausdrückliche
   Freigabe (docs/build.md, „Installation“).
4. Codec, Ausgangspegel, Latenz am Kopfhörer: unbekannt.

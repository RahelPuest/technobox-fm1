# Browser-Emulator: Start, Build, Hosting

Der Emulator ist ein **funktionaler Emulator**: dieselbe C-Engine (`core/`) als WebAssembly, dieselben Projekte,
Parameter-IDs und Sequencer-Regeln wie die Firmware. Er emuliert **nicht** die CPU des FM-1.

## Lokal starten

```sh
make web            # build/web-dist: technobox.wasm, index.html, src/, kits/, SHA256SUMS
make serve          # http://localhost:8080/
node tools/serve.mjs build/web-dist 8080 /technobox/   # wie unter einem Unterpfad (GitHub Pages)
```

Voraussetzung: Emscripten (`~/emsdk`, getestet mit emcc 6.0.13), Node ≥ 20. `file://` funktioniert nicht
(AudioWorklet und `fetch` brauchen HTTP).

## Produktionsbuild und Auslieferung

`tools/build_web.sh` erzeugt ein rein statisches Verzeichnis. Alle Pfade sind relativ (`new URL(..., document.baseURI)`),
daher läuft es unter jedem Unterpfad. Anforderungen an den Server:

| Datei | MIME-Typ | Hinweis |
|---|---|---|
| `technobox.wasm` | `application/wasm` | ohne Imports (`-sSTANDALONE_WASM`), 4 MiB fester Speicher, kein Wachstum |
| `src/worklet.js` | `text/javascript` | AudioWorklet-Modul; erhält die WASM-Bytes per `processorOptions` (Worklets können nicht `fetch`en) |
| `src/app.js`, `src/constants.js` | `text/javascript` | ES-Module |
| `kits/*.tbx`, `kits/index.json` | Text / JSON | |

Kein COOP/COEP nötig (kein SharedArrayBuffer). HTTPS oder localhost ist Pflicht für AudioWorklet und Web MIDI.

**Deploy:** `tools/make_site.sh VERSION` baut lokal (Device-Toolchain, Docker, Emscripten) die ganze Seite nach
`release/site`: Front-Page, FM-1-Emulator (`emu/`), diese Ansicht als `studio/`, Anleitung (`manual/`), den Web-Installer
von fm1-base (`install/`) und das Paket (`firmware/`). `.github/workflows/pages.yml` veröffentlicht `release/site` bei
jedem Push auf `main`, der sie ändert: **https://rahelpuest.github.io/technobox-fm1/**.

## Audio-Architektur

- `AudioContext({ sampleRate: 48000 })`; der Worklet rendert pro 128-Frame-Quantum `tb_w_render(128)`.
  Keine Allokation im `process()`: die Float-Views auf den WASM-Speicher entstehen einmal.
- Bedienung → `postMessage` → Befehlsqueue der Engine (dieselbe wie am Gerät) → am Blockanfang abgearbeitet.
- Zustand (Playhead, Pegel, Shaper, wartende Aktionen, Event-Log) ~30× pro Sekunde zurück.
- Texte (Projekte) gehen als UTF-8-Bytes hin und her: `TextEncoder` fehlt in AudioWorklet-Scopes.
- WAV-Export: zweite Instanz desselben `technobox.wasm` im Hauptthread, gleiches Projekt, Offline-Render in
  128er-Blöcken.

## Unterschiede zum Gerät

| | FM-1 | Browser |
|---|---|---|
| Abtastrate | 44 117,647 Hz | 48 000 Hz (vom Browser ggf. resampelt). Klang skaliert mit der Rate; Parität ist je Rate geprüft |
| Blockgröße | 128 Frames im I2S-Interrupt | 128 Frames im Worklet |
| Timing | sample-genau im Audio-Interrupt | sample-genau in der Engine; Bedienung erreicht die Engine mit Worklet- und Event-Loop-Latenz (nicht gemessen) |
| Bedienung | 27 Tasten, 7 Encoder, 240×240-Display | eigenes Bedienfeld (Maus, Touch, Tastatur) |
| Speicher | Flash-Store, 4 Objekte | `localStorage` + Datei-Export |
| MIDI | USB/TRS | Web MIDI (optional) |
| CPU-Last | **unbekannt** (HW-offen) | nicht aussagekräftig für das Gerät |

## FM-1-Emulator (1:1-Bedienoberfläche)

`make serve-emu` baut mit fm1-base (`build.py firmware/technobox --web`) die **echte Firmware** (`app.c` + Engine)
als WASM und zeigt sie im FM-1-Panel: Display 240×240, 27 Tasten mit LEDs, 14 Taster, 7 Encoder, MASTER.
http://localhost:8081/ → „Switch on“. Geprüft: Einschalten, PLAY, Display und LEDs laufen (Playwright-Screenshot).
Noch nicht Teil des Pages-Deploys.

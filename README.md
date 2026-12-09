# TECHNOBOX

**Berlin-Techno-Firmware für das M-VAVE FM-1** – Kick-Machines, aus deren Schlag die **Rumble Machine** eine
Hall-/Delay-Fahne formt, ein frei editierbarer **Volume Shaper** und ein sample-genauer Step-Sequencer mit Locks,
Microtiming, Ratchets und freien Spurlängen. Dazu ein **Browser-Emulator** mit derselben C-Engine als WebAssembly.

> **Nicht auf Hardware getestet.** TECHNOBOX lief bisher nativ, im Browser und in fm1-bases Host-Simulator. Das
> Device-Paket baut und besteht alle fm1-base-Prüfungen, wurde aber nie installiert (docs/build.md).

## Status 1.0.0 (Phasen 1–3 in Software; Phase 4 braucht das Gerät)

| | |
|---|---|
| Engine | 9 Kicks, 13 Percussion- und 15 Bass/Synth-Machines (je vier Klangregler, Spurfilter LP24/LP12/BP/HP mit F-ENV), Rumble als 5 Machines (HALL mit 6 Routings inkl. Mehrband, 3 Hall-Charaktere, 6 Presets, 3 Drive-Slots), Volume Shaper A/B, FX-Delay, Sequencer mit Locks, Micro, Ratchets, Slide, Bedingungen, freie Spurlängen; Punch-in-Bank, Snapshot/Recall, 4 Szenen mit MORPH, 16 Patterns, Spur-Loops, Fill, Makro |
| Geprüft | 539 Engine-Checks, 12 Golden-Renders (6 Kits × 2 Raten), Host-Simulator der ganzen FM-1-App, nativ/WASM-Parität (bit-identisch); Browser-Smoke in CI |
| FM-1-Paket | `technobox.fwsc`, Identität FM-1_8700; Stand 1.0.0 (2026-12-09): Image 325 KB, Pool 333/344 KB, .data+.bss 94/96 KB, RAM-Code 5/32 KB; letztes Release `technobox-1.0.0.fwsc` (FM-1_87010000); jeder Push baut das Paket auch in der CI (Artifact `technobox-fwsc`) |
| Offen | alles am Gerät (CPU, Installation), Hörprüfung – siehe [Feature-Matrix](docs/feature-matrix.md) |

## Online

**https://rahelpuest.github.io/technobox-fm1/**: [FM-1-Emulator](https://rahelpuest.github.io/technobox-fm1/emu/),
[Studio-Ansicht](https://rahelpuest.github.io/technobox-fm1/studio/),
[Anleitung](https://rahelpuest.github.io/technobox-fm1/manual/),
[Installer](https://rahelpuest.github.io/technobox-fm1/install/) (Chrome/Edge, Web MIDI; **ungetestet am Gerät, eigenes
Risiko**). Die Seite liegt fertig gebaut in `release/site` (`tools/make_site.sh VERSION`) und wird per
`.github/workflows/pages.yml` veröffentlicht.

## Schnellstart

```sh
git clone --recursive https://github.com/RahelPuest/technobox-fm1 technobox && cd technobox
make test               # Engine + Golden-Renders (WAVs in build/renders)
make web && make serve  # Emulator auf http://localhost:8080/ (Emscripten nötig)
make browser            # Playwright-Smoke-Test
make host               # FM-1-App im Host-Simulator (Screenshots, WAV in build/host-out)
make device             # .fwsc (Docker + JieLi-Toolchain + AC79-SDK)
make serve-emu          # die Firmware im originalen FM-1-Panel: http://localhost:8081/
```

## Aufbau

| Pfad | |
|---|---|
| `core/` | plattformunabhängige Engine (C99, float, kein double, keine Allokation): Parameter, Kicks, Rumble, Shaper, Sequencer, Projektformat |
| `firmware/technobox/` | FM-1-App auf fm1-base (Bedienung, Display, Flash) |
| `web/` | Browser-Emulator: WASM-Schnittstelle, AudioWorklet, Bedienfeld |
| `kits/` | Demo-Projekte (`.tbx`, gleiches Format auf Gerät und im Browser) |
| `tests/` | Engine-Tests, Render, Parität, Browser, Host-Skript, Golden-Hashes |
| `base/` | fm1-base (Submodul, gepinnt, unverändert) |

## Dokumentation

[Bedienungsanleitung](docs/manual.md) · [Hardware-Fakten](docs/hardware.md) · [Feature-Matrix](docs/feature-matrix.md) ·
[Emulator & Hosting](docs/emulator.md) · [Build, Tests, Installation](docs/build.md) · [Referenzen](docs/references.md)

MPL-2.0. Nicht mit M-VAVE verbunden; M-VAVE und FM-1 sind Marken ihrer Inhaber. Gebaut auf
[fm1-base](https://github.com/charlesvestal/fm1-base) und felucca-bsp ([Hinweise](THIRD_PARTY_NOTICES.md)).

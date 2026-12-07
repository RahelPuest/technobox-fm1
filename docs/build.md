# Build, Tests, Installation

Getestet auf macOS 14 (Apple Silicon), 2026-11-26.

## Voraussetzungen

| Was | Wofür | |
|---|---|---|
| C-Compiler, make | Engine-Tests, Renders | Xcode CLT |
| Emscripten (emcc 6.0.13) | `technobox.wasm` | `~/emsdk` |
| Node ≥ 20, `npm ci` | Paritätstest, Playwright 1.56.1 (gepinnt) | `npx playwright install chromium` |
| Python 3.10+, Pillow, fontTools, libfribidi | fm1-bases Font-Generator (Host- und Device-Build) | siehe `../jungle_os/docs/development/setup.md` |
| Docker, JieLi-Toolchain, AC79-SDK | Device-Paket `.fwsc` | `base/tools/get_toolchain.sh`; SDK `AC79NN_SDK_V1.2.1_2023-12-13` nach `~/fw-AC79_AIoT_SDK` (gitee `Jieli-Tech/fw-AC79_AIoT_SDK`, Commit `d179b448` auf `release/AC79NN_SDK_V1.2.0`; kein Tag, der Branch-HEAD hat einen anderen `uboot.boot`); `JIELI_TOOLCHAIN=~/.jieli/toolchain` und `AC79_SDK=~/fw-AC79_AIoT_SDK` setzen. Auf Apple Silicon reicht Colima statt Docker Desktop: `brew install colima docker`, `colima start --vm-type vz --vz-rosetta` |

```sh
git clone --recursive https://github.com/RahelPuest/technobox-fm1 technobox && cd technobox    # base/ = fm1-base b0976f2 (gepinnt)
make test       # 89 Engine-Checks + Golden-Renders (48 kHz und 44,1176 kHz)
make parity     # WASM-Build + nativ/WASM-Vergleich
make browser    # Playwright: Desktop + Touch, unter /technobox/
make host       # fm1-base Host-Simulator, ganze App per Skript (tests/host/smoke.txt)
make device     # firmware/technobox/build/technobox.fwsc (Docker muss laufen)
```

## Tests und Toleranzen

- **Engine** (`tests/test_core.c`): feste Seeds (Kick-Rauschen `0x5EED`, Fuzz `12345`), Event-Log mit
  Sample-Zeitpunkten (Microtiming, Ratchets, 15/16, quantisierte Mutes, A/B), Stille ohne Kick, Send Cut, Return
  Mute, Freeze, alle Routings und Drive-Typen mit Extremwerten und schnellen Wechseln (keine NaN/Inf, begrenzt),
  Shaper-Kurven, Split-Summe, Projekt-Roundtrip und 9 ungültige Importe.
- **Golden-Renders** (`tools/check_golden.sh`, `tests/golden.txt`): FNV-1a über die Float-Samples von 8 Takten.
  Eine absichtliche Klangänderung erst anhören (`build/renders/*.wav`), dann `UPDATE=1 tools/check_golden.sh`.
- **Parität nativ ↔ WASM** (`tests/parity.mjs`): Toleranz **1e-5 absolut** (≈ −100 dBFS). Begründung: Die Engine
  benutzt keine libm-Funktionen (eigene Polynome in `core/tb_math.h`), nur IEEE-754-Single-Operationen, kompiliert
  mit `-ffp-contract=off` (keine FMA-Verschmelzung). Damit ist Bitgleichheit zu erwarten; gemessen: **0,0
  Abweichung, 100 % bitgleich** bei beiden Raten. Die Toleranz fängt nur Compiler-Unterschiede ab (z. B. andere
  emcc-Version im CI).
- **Browser** (`tests/web/smoke.spec.js`): Audio-Start, Playback mit gemessenem Pegel (AnalyserNode am
  Engine-Ausgang, RMS > 0,02, Peak ≤ 1), Machine-Wechsel, Lock per Tastatur setzen/entfernen, Shaper-Punkt
  hinzufügen/löschen, Send Cut per Taste, Freeze, Export → Import → Tempo übernommen, fehlerhafter Import
  abgewiesen (Zeile 2) ohne Änderung, Touch: Step antippen, Playback-Pegel.
- **Host-Simulator** (`tests/host/smoke.txt`): ganze FM-1-App: Boot mit Demo, Playback mit Pegel, Step-Toggle per
  Taste, Lock durch Halten + Drehen, Machine per PRESET, Send Cut/Freeze/A-B auf schwarzen Tasten, Seiten, SAVE
  schreibt den Flash.

## Reproduzierbarkeit

Gepinnt: fm1-base `b0976f2` (Submodul, unverändert), felucca-bsp `5b0879b`, Playwright 1.56.1, emcc 6.0.13 (lokal
und CI). Der Web-Build schreibt `build/web-dist/SHA256SUMS`. Das Device-Paket trägt die Build-ID (`FM1B_BUILD`) und
`build/firmware.json`. Release-Pakete mit Version (`build.py . --release X.Y`) brauchen `install`/`screenshot` in
`fm1.toml` und ein öffentliches Repo – **offen** (Phase 4).

## Installation am FM-1 – noch nie ausgeführt

> Kein TECHNOBOX-Build wurde je auf ein FM-1 geschrieben. Flashen nur mit ausdrücklicher Freigabe, Schritt für
> Schritt. Der Weg ist fm1-bases; TECHNOBOX fügt dem Update-Pfad nichts hinzu.

Geplante Schritte (aus fm1-base/JUNGLE-OS-Doku, für TECHNOBOX **unverifiziert**):

1. Sicherung: Werks-Patches liegen im Datenbereich 0x97000..0xDFFFF, den TECHNOBOX für sein Projekt nutzt
   (Objekte bei 0x97000–0x9E000). Vorher sichern (fm1-bases Installer-Seite bzw. `base/tools/fm1_backup.py`; deren
   README lesen).
2. M-VAVEs Paket für das Gerät (z. B. `FM-1_015.fwsc`) bereithalten: darüber geht es zurück.
3. `pip3 install mido python-rtmidi && python3 base/tools/fm1_install.py firmware/technobox/build/technobox.fwsc`
   (Identität FM-1_8700).
4. Erster Start: Demo „First Cut“ läuft mit PLAY. Dann CPU-Last und Aussetzer prüfen (HW-offen).
5. Zurück: `python3 base/tools/fm1_install.py FM-1_015.fwsc`, dann ggf. Sicherung zurückspielen.

Risiken: Der Update-Loader schreibt nur 0x04000..0x92FFF (Bootloader, Kalibrierung bleiben); fm1-base hat einen
Safe-Mode nach wiederholten Abstürzen; als letzter Weg der Soft-UBOOT-Einstieg (docs/hardware.md).

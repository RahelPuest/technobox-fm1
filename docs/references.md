# TECHNOBOX references

Checked 2026-11-26 through the GitHub API (`gh api repos/…`, `…/commits?per_page=1`, `…/contents/<path>`). Nothing
was cloned, built, installed or flashed. "HEAD" is the default-branch commit the API returned that day. Every path
listed below was confirmed to exist at that HEAD with a `contents` call. Licences are GitHub's SPDX detection. Where
GitHub reports `NOASSERTION` or none, the licence file or file headers were read, and the table says so.

Earlier audits these notes build on (same author, not changed): `../jungle_os/THIRD_PARTY_NOTICES.md`,
`../jungle_os/docs/research/upstream-audit.md` (2026-11-10), `../digitone/docs/RESEARCH.md` (the TONIC platform and
Digitone study).

Copy rule for an MPL-2.0 firmware: **MIT / BSD / MPL-2.0 code may be copied, with its notice kept and an entry in
THIRD_PARTY_NOTICES. GPL code may not: concepts only.** "Concepts only" means we may use published facts,
measurements and interface shapes, and we write every line ourselves.

## 1. FM-1 platform and tooling

| Project | URL | Commit looked at | Licence | Verified paths | Pattern observed | Use in TECHNOBOX |
|---|---|---|---|---|---|---|
| **fm1-base** | https://github.com/charlesvestal/fm1-base | HEAD `30397702339c2ecb8fe20aa89e4cda0b4975f0d8` (2026-11-26). Earlier pin `b0976f295ccaeaf77a8053a5a785a9cc21f5345f` (2026-11-08): HEAD is **172 commits ahead, 0 behind**, 241 files changed | MPL-2.0, per file (`LICENSING.md`) | `include/plat.h`, `include/fastmath.h`, `device/plat_fm1.c`, `device/gfx.c`, `host/plat_host.c`, `host/build_host.sh`, `web/emu/{emu_web.c,worklet.js}`, `tools/build.py`, `tools/fm1_install.py`, `template/{app.c,fm1.toml}` | A platform layer behind `plat.h`, with the app supplying the audio-block callback. The same app is built for the device, a host simulator and WASM: `web/emu/worklet.js` runs `app.wasm` 128 frames per render quantum and sends the screen and LEDs to the page about 30 times a second. An `fm1.toml` holds the build switches, and the build runs static safety checks | **Foundation**: an unmodified git submodule. Our browser emulator should follow the `web/emu` worklet contract rather than invent a new one. **Caution:** `link/` (Ableton Link) is **GPL-3.0-only** and opt-in (`link = true`). TECHNOBOX must keep it off, and `build.py` refuses it unless the app declares GPL |
| **felucca-bsp** | https://github.com/hugelton/felucca-bsp | HEAD `fdd709fd0066b878b03c144776404d63811db13e` (2026-11-26). This is fm1-base HEAD's `bsp` submodule pointer; `b0976f2` points to `5b0879bfadc69a17dbebb917fb6b86d516f19c44` | MPL-2.0 | `LICENSE`, `LICENSING.md`, `chip/` (e.g. `fm1_isr.S`, `fm1_flash.h`, `fm1_xip.h`, `usb.c`), `boards/fm1/`, `loader/` | Register-level AC791N HAL: startup, ISR, XIP flash, USB device and host, second core | Comes in through fm1-base's submodule. Not used directly |
| fm1_open (M-VAVE official) | https://github.com/m-vave/fm1_open | HEAD `4c7496daac04a95ff10d1afdcc8f9ead2dbabc41` (2026-10-21) | GitHub: NOASSERTION. `LICENSE.md`: **GPL-3.0-only with a linking exception** for the binary `sdk/lib/libfm1_engine.a`; the SDK binaries are proprietary (`THIRD_PARTY.md`) | `LICENSE.md`, `THIRD_PARTY.md`, `app/`, `sdk/`, `web/` | The vendor app runs on a closed binary engine library | **Not used**: GPL plus a proprietary blob. Reference for stock behaviour only |
| fm1-emu | https://github.com/joakimeriksson/fm1-emu | HEAD `736aded65c8e2e9d652cf595fca248734483a877` (2026-11-23) | **MIT** (the earlier audit said only "see its LICENSE") | `LICENSE`, `README.md`, `crates/`, `isa/`, `web/` | A Rust instruction-level emulator of the whole FM-1. It runs firmware images unchanged, natively, in the browser and as AU/VST3 | A test tool: runs our `.fwsc` images for CPU lower bounds. Not linked into the firmware |
| TONIC | https://github.com/RahelPuest/tonic-fm1 | HEAD `e84b38efb801cd5ef349d09921b9f14789310670` (2026-11-13). JUNGLE OS studied `64634b6` | MPL-2.0 | `LICENSING.md`, `base` (submodule → fm1-base), `tonic/` (`app.c`, `engine`, `core`, `web`, `fm1.toml`), `docs/` | An fm1-base app with a 64-step sequencer, p-locks, 12 voices, a browser emulator and a web installer | Closest model for structure (app on fm1-base, p-lock UI, emulator page). Its code could be copied under MPL-2.0, but we **copy none** |
| fm1-break-choppah | https://github.com/profikid/fm1-break-choppah | HEAD `9321254f9070ef08a6fa5e88652f3f903937452c` | MPL-2.0 | `base` (submodule), `app/`, `firmware.json`, `fmhub.json` | A minimal fm1-base app layout | Layout cross-check only |
| fm1-firmware-collection | https://github.com/2bbb/fm1-firmware-collection | HEAD `ff7f58c9c25895cd08f2bc1a9dba191c65c36d02` | MIT | `CATALOG.md`, `firmwares/`, `catalog/` | An index of community firmwares as submodules, with CI builds | A survey index. Not inspected further |

## 2. FM-1 instrument firmwares (all GPL-3.0: concepts only)

| Project | URL | Commit | Licence | Verified paths | Pattern observed (from the JUNGLE OS audit, re-checked to exist) |
|---|---|---|---|---|---|
| X0X | https://github.com/charlesvestal/fm1-x0x | HEAD `6515e77d978c23414c80162558532f0b4312dd4f` (2026-11-21). Audit was at `a0d1a13` | GPL-3.0 | `firmware/src/seq/sequencer.{h,c}`, `firmware/src/dsp/breaks.h`, `LICENSING.md` | Sample-accurate events: the render is split at each due event, with Q8 fractional times. Swing comes from each step's grid slot. 909/808 voices and two 303s |
| SLOOP | https://github.com/isod89/sloop-fm1 | HEAD `bac9c05ea7627449405aa10e48da21d75b6c8c56` (2.8.5, unchanged since the audit) | GPL-3.0 | `firmware/src/seq.c`, `firmware/src/storage.c`, `firmware/src/drum_synth.c`, `web/EDITOR_PROTOCOL.md` | Sequencer on a 32-sample control grid. MIDI clock smoothed with an 8-beat mean and a 500 ms timeout. SysEx editor protocol that commits the header last, after a CRC check |
| Felucca | https://github.com/hugelton/Felucca | HEAD `ac8cc0ef5da45fcea23f064bf811298aa485b03e` (2026-11-24; README: not actively maintained). Audit was at `63f88ec` (1.6.1) | GPL-3.0 (its engines submodule is **MIT**, below) | `firmware/src/eng_sample.c`, `firmware/src/drum_voice.c`, `firmware/src/editor_backup.c`, `.gitmodules` | Ancestor of most forks. Saves only while stopped, because a flash erase stalls XIP |
| Felucca-Engines | https://github.com/hugelton/Felucca-Engines | HEAD `1fa016b9702a76e2767b2bd9f108333f7c46e592` | **MIT** | `LICENSE`, `README.md`, `src/` | ANALOG / LOFI / TRIO / WHEEL / NOISE / PHASE synth engines | Could be copied with notice. **Not adopted** |
| PIGEON | https://github.com/TheShrimpBlimp/pigeon | HEAD `036fb2625c6416c1841a0bf9021a52015d4c662b` (unchanged) | GPL-3.0 | `firmware/src/usb_sample_rx.h`, `LICENSE` | Records USB audio from the host into flash, with a 500 KiB sample pool |
| sloopDX | https://github.com/zvenson/dxsloop | HEAD `8c1035b79d860edcb6f23556910206332669dac8` (unchanged) | GPL-3.0 | (root only) | SLOOP fork |
| Skiff | https://github.com/illuminus5/skiff | HEAD `392c1dfab4d8d2700e0d24f1ef61cc071d2529ab` | GPL-3.0 (a Felucca 1.1.5 fork, per `LICENSING.md`) | `DESIGN.md`, `firmware/`, `web/`, `LICENSING.md` | Six-track groovebox with 14 synth and drum engines. A UI comparison point for a multi-track drum and synth box |
| Drumtonic | https://github.com/fc79/drumtonic | HEAD `b0497460d3616597bcc3f590b239d33b965695ee` | GPL-3.0 (Dinghy/Felucca platform) | `LICENSING.md`, `firmware/`, `web/` | Synthesis drum machine. The closest functional overlap with TECHNOBOX's drum section |
| U0U | https://github.com/youlisse/U0U | HEAD `ab778aa64743ad4fcb4d3c554b06208c1d0fc146` | GPL-3.0 (Felucca-based) | `LICENSING.md`, `firmware/`, `site/` | Drum step sequencer with step FX |

Also found by `gh search repos` but not inspected (all GPL-3.0 unless noted): `jazzyrhythmer/rhythmer`,
`vandalismcode/grus`, `distraub/glitchdrums-fm1`, `michaeljsmalley/fm1-linear` (no licence), `joakimeriksson/fm1-dock`,
`GRiMMBIENT/grimm`, `SikkenWorks/BEETLE` (tracker), `jakehandy/fm1-browser-simulator` (MIT), `simonjohansson/fm1-emulator`
(GPL-2.0). The searches "fm1 techno" and "fm1 909" returned nothing: no Berlin-techno-focused FM-1 firmware was found.

## 3. Comparable open-source instruments, DSP libraries and ports

| Project | URL | Commit | Licence | Verified paths | Pattern observed | Suitability / copy status |
|---|---|---|---|---|---|---|
| Mutable Instruments eurorack | https://github.com/pichenettes/eurorack | HEAD `f4cfa7697095a28d292bff758beb51deb49b5a86` (2026-10-12) | GitHub: none. README: **STM32 code MIT**, AVR code GPL-3.0, hardware CC-BY-SA-3.0. The MIT header was read in `analog_bass_drum.h` | `plaits/dsp/drums/analog_bass_drum.h`, `plaits/dsp/drums/synthetic_bass_drum.h`, `plaits/dsp/drums/hi_hat.h`, `peaks/drums/{bass_drum,high_hat}.cc`, `plaits/dsp/engine/engine.h` | Float, block-based, allocation-free drum models: a resonant-filter "analog" kick versus a swept-oscillator "synthetic" kick, and a hi-hat from six square waves into a band-pass. Engines share a common interface | Best technical reference for kick, hat and rimshot models. MIT, so copyable with notice. **Not adopted**: our DSP is original. Watch the per-directory split: never take AVR code |
| stmlib | https://github.com/pichenettes/stmlib | HEAD `d18def816c51d1da0c108236928b2bbd25c17481` (2023-09-03) | MIT (`LICENSE`: "Except when noted otherwise … MIT") | `dsp/dsp.h`, `dsp/filter.h`, `utils/random.h` | SVF, one-pole and parameter-interpolation helpers used by the MI DSP | Concept reference for filters. Not adopted |
| DaisySP | https://github.com/electro-smith/DaisySP | HEAD `2c72eaf9eac5fc0dca1919d65d606da907832618` (2026-09-28) | GitHub: NOASSERTION. `LICENSE` reads **MIT** (Electrosmith). Unverified: whether any module derives from an LGPL source; check each file before any use | `LICENSE`, `Source/daisysp.h`, `Source/Drums/{analogbassdrum,synthbassdrum,hihat}.h`, `CMakeLists.txt` | Per-sample `Process()` C++ classes, many ported from Plaits/Peaks | Shows how MI drums look as standalone classes. Per-sample calls are a poor fit for the FM-1's block budget. Not adopted |
| libDaisy | https://github.com/electro-smith/libDaisy | HEAD `03fa8c517bb8e81d2f4a26245b28b822d0197afd` (2026-11-24) | MIT | `src/daisy_seed.h`, `src/hid/audio.h`, `src/per/sai.h`, `core/Makefile` | A HAL that hands the app an audio-block callback, with the build in a shared Makefile | Confirms the fm1-base split (platform + callback + shared make). Concepts only (nothing to take) |
| Synthstrom Deluge | https://github.com/SynthstromAudible/DelugeFirmware | HEAD `c4498955137f96364dd4d1608baf97f654262860` (2026-11-26) | GPL-3.0 (the file header says "or later") | `src/deluge/model/note/note_locks.h`, `src/deluge/model/note/note_row.h`, `src/deluge/modulation/automation/auto_param.h`, `src/deluge/storage/storage_manager.h`, `src/deluge/model/drum/drum.h`, `dbt.py` | **P-locks:** each Note holds a 16-bit index into a song-wide pool of immutable, deduplicated LockSets, with at most 8 locks a note. Editing a lock interns a new set, so copy and undo stay cheap. Songs are stored as XML/JSON files. Kits are rows of drums | Strong design idea for compact p-lock storage (an index into an interned pool). **Concepts only** |
| zicBox | https://github.com/apiel/zicBox | HEAD `e6642123476e1c7103aaa08a017886f1ada0391c` (2026-11-15) | GPL-3.0 | `audio/engines/DrumKick23.h`, `audio/engines/EngineBase.h`, `audio/KickEnvTableGenerator.h`, `LICENSE` | Open groovebox (Linux/MCU) with many drum engines on one `EngineBase`. Kick envelopes are precomputed tables | Ideas on kick envelopes and table-driven transients. **Concepts only** |
| Open303 | https://github.com/RobinSchmidt/Open303 | HEAD `313bf0d9ade7c1dcb6b3a74f5ea1780a29d70074` (2024-03-29) | GitHub: NOASSERTION. `License.txt`: **MIT** (Robin Schmidt 2009) | `Source/DSPCode/rosic_Open303.h`, `Source/DSPCode/rosic_TeeBeeFilter.h`, `Source/DSPCode/rosic_AcidSequencer.h`, `License.txt` | TB-303 voice (TeeBee filter, accent and slide) plus a 303-style pattern sequencer | Reference for a 303-style bass line. Copyable with notice. **Not adopted** |
| AcidBox | https://github.com/copych/AcidBox | HEAD `89dfa6d99a660d231430bdb27f33eaae33649be9` (2025-03-07) | MIT (it bundles Open303 `rosic_*` files, also MIT) | `AcidBox.ino`, `config.h`, `synthvoice.h`, `sampler.h`, `rosic_TeeBeeFilter.h`, `LICENSE` | Embedded 44.1 kHz combo of two 303s and an 808 on a dual-core ESP32, with an FX chain and generative patterns (`AcidBanger.ino`) | The closest embedded peer to a techno box. Shows a cheap-MCU CPU budget and a pattern-generator idea. Not adopted |
| VCV AudibleInstruments | https://github.com/VCVRack/AudibleInstruments | HEAD `a1cd335ec6ac44e8be55891854015bf0763f8552` (2022-04-19) | GitHub: NOASSERTION. `LICENSE.md`: src **GPL-3.0-or-later** (panels © Emilie Gillet, used with permission) | `src/Plaits.cpp`, `plugin.json`, `Makefile`, `LICENSE.md` | Wraps MI firmware DSP unmodified behind a host plugin API. This is the same "firmware DSP in a host" pattern as our WASM emulator | Concepts only. Note: wrapping MIT DSP in a GPL host does not make the DSP GPL |
| mi-plaits-dsp-rs | https://github.com/sourcebox/mi-plaits-dsp-rs | HEAD `d615458aab7239eee544811de8d76ae7ac6b07db` (2026-11-19) | MIT | `src/drums/`, `src/engine/`, `src/lib.rs` | A Rust port of Plaits that is `no_std` and allocation-free | Shows that MI DSP ports cleanly to wasm32 |
| mi-plaits-wasm | https://github.com/Davor111/mi-plaits-wasm | HEAD `95b5e3cfbc7668f7b0a402df3d24458b1a4c7cd9` (branch `wasm-worklet`, 2026-08-28) | **none** (no licence file = all rights reserved) | `src/lib.rs`, `build.sh`, `docs/` | The DSP compiled to `wasm32-unknown-unknown` and driven from an AudioWorklet, started by a user gesture | A pattern reference for the browser side only. **Do not copy anything** |

## 4. Decisions for TECHNOBOX

1. **Platform:** fm1-base, as an **unmodified git submodule** (MPL-2.0), with felucca-bsp as its own submodule (MPL-2.0).
   We pin an exact commit. The JUNGLE OS-tested pin is `b0976f2` (bsp `5b0879b`). HEAD `3039770` (bsp `fdd709f`) is
   172 commits newer. We take HEAD only after the host simulator and the emulator run clean on it, and we record the
   chosen SHA in THIRD_PARTY_NOTICES. We keep `link = false`: Ableton Link is fm1-base's only GPL-3.0 part.
2. **All DSP is original TECHNOBOX code** (MPL-2.0, an SPDX header in every file). That covers drums, bass, FX,
   sequencer and p-lock store.
3. **GPL projects are concepts only.** This covers SLOOP, X0X, Felucca, PIGEON, sloopDX, Skiff, Drumtonic, U0U, Deluge,
   zicBox, VCV AudibleInstruments and M-VAVE fm1_open. We record facts and ideas with a citation and copy no code, data,
   presets or samples. The repo with no licence (mi-plaits-wasm) gets the same treatment.
4. **Permissive code we could adopt later, with notice:** MI eurorack STM32 DSP and stmlib (MIT), DaisySP (MIT, checked
   file by file), Open303 / AcidBox (MIT), Felucca-Engines (MIT), TONIC (MPL-2.0). **We currently adopt none of it.**
   If that changes, the file keeps its upstream notice and gets an entry in THIRD_PARTY_NOTICES with its commit SHA.
5. **Browser emulator:** the C engine is compiled to WASM inside an AudioWorklet, using fm1-base's
   `web/emu` contract (128-frame quanta, a screen and LED snapshot about 30 times a second). fm1-emu (MIT) is a test
   tool only.

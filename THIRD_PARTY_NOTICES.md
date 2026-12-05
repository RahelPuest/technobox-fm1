# Third-party notices

| Komponente | Ort | Upstream | Commit | Lizenz | Geändert |
|---|---|---|---|---|---|
| fm1-base (Plattform, Build-Tools, Host-Simulator, Installer) | `base/` (Submodul) | https://github.com/charlesvestal/fm1-base | `b0976f295ccaeaf77a8053a5a785a9cc21f5345f` | MPL-2.0 | nein |
| felucca-bsp | `base/bsp/` (Submodul von fm1-base) | https://github.com/hugelton/felucca-bsp | `5b0879bfadc69a17dbebb917fb6b86d516f19c44` | MPL-2.0 | nein |
| TONIC: OLED-Pixelfonts (`oled_font.h`, unverändert) und Zeichenkern (`oled.c`: Bildpuffer, Primitive, Band-Versand; ohne Text-Audit, eigene Farbtabelle) | `firmware/technobox/oled_font.h`, `firmware/technobox/oled.c` | lokales Schwesterprojekt `../tonic-fm1` (`tonic/app/oled_font.h`, `tonic/app/draw.c`) | `e84b38efb801` | MPL-2.0 | `oled.c`: ja |
| Barlow Semi Condensed (Fonts, zur Buildzeit gerendert) | über fm1-base | – | – | SIL OFL 1.1 | nein |
| JieLi AC79 SDK: `uboot.boot`, `cfg_tool.bin`, `eq_cfg_hw.bin` (vom fm1-base-Build ins `.fwsc` gelegt, nicht im Repo) | lokales SDK | https://gitee.com/Jieli-Tech/fw-AC79_AIoT_SDK (AC79NN_SDK_V1.2.1_2023-12-13) | – | Apache-2.0 | nein |
| Playwright (nur Tests) | `node_modules/` | https://github.com/microsoft/playwright | 1.56.1 | Apache-2.0 | – |

fm1-bases optionaler Ableton-Link-Teil (`link = true`) ist GPL-3.0 und **nicht** eingeschaltet.

Alles unter `core/`, `firmware/`, `web/`, `tests/`, `tools/`, `kits/` und `docs/` ist eigene TECHNOBOX-Arbeit
(MPL-2.0). Keine fremden Samples, kein übernommener Code. GPL-Projekte (SLOOP, X0X, Felucca, PIGEON, Deluge u. a.)
wurden nur als Konzepte betrachtet; Liste mit Commits und Lizenzen: docs/references.md.

Verfahren, denen die DSP folgt: Zavalishin, „The Art of VA Filter Design“ (TPT-SVF); Jot & Chaigne 1991
(Feedback Delay Network, hier 4 Leitungen mit Householder-Matrix); Chowning 1973 (FM).

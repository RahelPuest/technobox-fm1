/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* TECHNOBOX's half of the contract with fm1-base (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "TECHNOBOX"
#define APP_SPLASH_RGB RGB(255, 90, 31)
#define APP_BLOCK 128u                   /* 2.9 ms at 44.1 kHz */
#define APP_CPU_KHZ
#define APP_CANVAS_PX (240u * 64u)   /* as TONIC: the screen goes in bands of 24 rows (oled.c), the splash needs 64 */

/* the store: the panel calibration (the platform's), and the project as text in up to 16 objects (<= 61,440 B: 16
 * patterns). Each object an A/B pair of 4 KiB sectors, one after another from 0x97000 (the first four where 0.2.0 had
 * them), in the data area plat.h names (0x97000..0xDFFFF) */
#define APP_NPROJ 16
enum { OBJ_PANEL, OBJ_P0, OBJ_NOBJ = OBJ_P0 + APP_NPROJ };
#define APP_STORE_MAP {0xDC000u, 0x97000u, 0x99000u, 0x9B000u, 0x9D000u, 0x9F000u, 0xA1000u, 0xA3000u, 0xA5000u, \
                       0xA7000u, 0xA9000u, 0xAB000u, 0xAD000u, 0xAF000u, 0xB1000u, 0xB3000u, 0xB5000u}

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);

/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 TECHNOBOX contributors */
/* The -O2 unit (fm1.toml o2): the TECHNOBOX core, the same files the tests and the browser build. */
#define TB_SR_MAX 44118 /* the FM-1 runs at 44,117.6 Hz: buffers sized for it (app.c says the same) */
#define TB_NLOG 16      /* no log on the FM-1 (app.c: log_on 0; says the same) */
#include "../../core/tb_params.c"
#include "../../core/tb_voice.c"
#include "../../core/tb_kick.c"
#include "../../core/tb_shaper.c"
#include "../../core/tb_rumble.c"
#include "../../core/tb_engine.c"
#include "../../core/tb_project.c"

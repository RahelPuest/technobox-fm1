# SPDX-License-Identifier: MPL-2.0
# TECHNOBOX: make test (engine, renders, golden hashes) | make sweep (the machines' sounds over their ranges) | make web | make parity | make browser | make host | make device
# make emu / make serve-emu: the FM-1 emulator (fm1-base): the real firmware with the FM-1's panel, http://localhost:8081/
CC ?= cc
CFLAGS = -std=c99 -O2 -ffp-contract=off -Wall -Wextra -Wno-unused-parameter -Wno-unused-function -Wdouble-promotion -Werror=double-promotion
CORE = $(wildcard core/*.c)
HDR = $(wildcard core/*.h)
B = build

all: test
$(B)/test_core: tests/test_core.c $(CORE) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-double-promotion -Wno-error=double-promotion -o $@ tests/test_core.c $(CORE) -lm
$(B)/render: tests/render.c $(CORE) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-double-promotion -Wno-error=double-promotion -o $@ tests/render.c $(CORE) -lm
$(B)/machine_sweep: tools/machine_sweep.c $(CORE) $(HDR)
	@mkdir -p $(B)
	$(CC) $(CFLAGS) -Wno-double-promotion -Wno-error=double-promotion -o $@ tools/machine_sweep.c $(CORE) -lm
sweep: $(B)/machine_sweep
	./$(B)/machine_sweep
sweep-gen: $(B)/machine_sweep
	./$(B)/machine_sweep --gen core/tb_sweet.h
test: $(B)/test_core $(B)/render
	./$(B)/test_core kits/01-first-cut.tbx
	tools/check_golden.sh
web:
	tools/build_web.sh
parity: test web
	for k in kits/*.tbx; do n=$$(basename $$k .tbx); \
	  node tests/parity.mjs $(B)/web-dist/technobox.wasm $$k $(B)/renders/$$n-48000.f32 48000 || exit 1; \
	  node tests/parity.mjs $(B)/web-dist/technobox.wasm $$k $(B)/renders/$$n-44118.f32 44117.647 || exit 1; done
	./$(B)/render tests/fx-parity.tbx 8 48000 $(B)/renders/fx-parity.wav $(B)/renders/fx-parity.f32 >/dev/null
	node tests/parity.mjs $(B)/web-dist/technobox.wasm tests/fx-parity.tbx $(B)/renders/fx-parity.f32 48000 || exit 1
browser: web
	npx playwright test --grep-invert screenshot
host:
	cd firmware/technobox && python3 ../../base/tools/build.py . --host
	mkdir -p $(B)/host-out && firmware/technobox/build/host/technobox_host tests/host/smoke.txt $(B)/host-out
device:
	cd firmware/technobox && python3 ../../base/tools/build.py .
emu:
	cd firmware/technobox && python3 ../../base/tools/build.py . --web
serve-emu: emu
	node tools/serve.mjs firmware/technobox/build/emu 8081
serve: web
	node tools/serve.mjs $(B)/web-dist 8080
clean:
	rm -rf $(B) firmware/technobox/build test-results playwright-report
.PHONY: all test web parity browser host device emu serve-emu serve clean

SHELL := /bin/bash
.PHONY: release test emulator remote research fetch clean
.DEFAULT_GOAL := release
PORT ?= 8733

fetch:
	bash tools/fetch.sh

research: fetch
	python3 tools/inventory.py | diff -u docs/archive.txt -

build/.kernel: kernel/arch/arm/mach-pxa/palmt3.c kernel/configure.py kernel/t3.patch tools/kernel.sh tools/sources | fetch
	bash tools/kernel.sh
	touch $@

build/.musl: tools/musl.sh tools/sources | fetch
	bash tools/musl.sh
	touch $@

build/.busybox: build/.musl tools/busybox.sh rootfs/applets
	bash tools/busybox.sh >build/busy.log 2>&1 || { tail -40 build/busy.log; exit 1; }
	touch $@

release: build/.kernel build/.busybox
	bash tools/gui.sh
	bash tools/initramfs.sh
	bash tools/system.sh >build/system.log 2>&1 || { tail -40 build/system.log; exit 1; }
	bash tools/launcher.sh
	python3 tools/package.py

test: release
	python3 tests/package.py
	gcc -std=gnu99 -Wall -Wextra -Ibuild tests/gui.c gui/term.c -o build/test-gui
	build/test-gui

emulator: test
	python3 tools/capture.py

remote:
	python3 tools/remote.py --port $(PORT)

clean:
	rm -rf build/src build/host build/.*-ready build/.kernel build/.musl build/.busybox build/launcher build/system build/sd

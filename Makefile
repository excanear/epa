.PHONY: setup build run test test-unit test-smoke clean

setup:
	scripts/setup.sh

build:
	scripts/build.sh

run:
	scripts/run-qemu.sh

test: test-unit test-smoke

test-unit:
	scripts/test-unit.sh

test-smoke:
	tests/smoke/boot_smoke.sh

clean:
	rm -rf build

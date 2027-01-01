.PHONY: setup build run test test-unit test-smoke test-uefi test-iso clean

setup:
	scripts/setup.sh

build:
	scripts/build.sh

run:
	scripts/run-qemu.sh

test: test-unit test-smoke test-uefi test-iso

test-unit:
	scripts/test-unit.sh

test-smoke:
	tests/smoke/boot_smoke.sh

test-uefi:
	tests/smoke/uefi_smoke.sh

test-iso:
	tests/smoke/iso_smoke.sh

clean:
	rm -rf build

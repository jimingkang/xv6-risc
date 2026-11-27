.PHONY: native flash-native hosted
native:
	python baremetal/tools/build.py

# Explicit target: requires an already-matching bootloader and partition table.
flash-native: native
	@test -n "$(PORT)" || (echo 'Use: make flash-native PORT=/dev/cu.usbserial-1130'; exit 1)
	python -m esptool --chip esp32 --port "$(PORT)" --baud 460800 write-flash --flash-mode dio --flash-freq 40m --flash-size 4MB 0x10000 baremetal/build/esp_xv6_native.bin

hosted:
	idf.py build

#!/usr/bin/env python3
"""Reset a flashed ESP32, run serial smoke tests, then reboot (RAM data is lost)."""
import argparse
import re
import time
from pathlib import Path
import serial
from esptool.reset import HardReset

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port', required=True)
parser.add_argument('--log', type=Path, default=Path(__file__).resolve().parents[1] / 'docs/hardware-smoke.log')
args = parser.parse_args()
log_path = args.log
log_path.parent.mkdir(parents=True, exist_ok=True)
log = log_path.open('w')
ser = serial.Serial(port=None, baudrate=115200, timeout=0.1)
ser.dtr = False
ser.rts = False
ser.port = args.port
ser.open()
prompt = re.compile(rb'xv6:[^\r\n]*\$ ')

def output(data):
    text = data.decode('utf-8', errors='replace')
    print(text, end='', flush=True)
    log.write(text)
    log.flush()

def receive(timeout=20):
    data = bytearray()
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        chunk = ser.read(4096)
        if chunk:
            data.extend(chunk)
            if prompt.search(data):
                output(data)
                return bytes(data)
    output(data)
    raise RuntimeError('Timed out waiting for xv6 shell prompt')

def command(text, expected=None):
    ser.write(text.encode() + b'\r')
    ser.flush()
    data = receive()
    if expected is not None and expected not in data:
        raise AssertionError(f'Missing expected output for {text}: {expected!r}')
    if any(x in data for x in [b'Guru Meditation', b'esp-xv6 panic:', b'Task watchdog got triggered', b'Brownout detector']):
        raise AssertionError(f'Device failure during {text}')
    return data

try:
    ser.reset_input_buffer()
    HardReset(ser)()
    boot = receive()
    assert b'rootfs mounted: 128 KiB' in boot
    assert b'esp-xv6 M1' in boot
    command('cat /README', b'native Xtensa LX6')
    for _ in range(3):
        command('selftest', b'selftest: PASS')
    command('mkdir /hil')
    command('write /hil/hello "hello ESP32-CAM"')
    command('append /hil/hello "second line"')
    command('cat /hil/hello', b'hello ESP32-CAM\r\nsecond line')
    command('ln /hil/hello /hil/link')
    command('stat /hil/link', b'links=2')
    command('rm /hil/hello')
    command('cat /hil/link', b'hello ESP32-CAM')
    command('tasks', b'CPU(sample)')
    command('mem', b'PSRAM free/largest')
    command('sleep 100')
    command('uptime', b'ms')
    command('reboot', b'rootfs mounted: 128 KiB')
    command('ls /hil', b'Command failed.')
    command('cat /README', b'native Xtensa LX6')
    command('selftest', b'selftest: PASS')
    result = '\nHARDWARE SMOKE TEST PASSED\n'
    print(result, flush=True)
    log.write(result)
finally:
    log.close()
    ser.close()

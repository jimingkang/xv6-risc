#!/usr/bin/env python3
"""Reset an already-flashed native M2 image and validate scheduling and files. RAM data is lost."""
import argparse
import re,time
from pathlib import Path
import serial
from esptool.reset import HardReset
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--port',required=True)
parser.add_argument('--log',type=Path,default=Path(__file__).resolve().parents[2]/'docs/native-hardware.log')
args=parser.parse_args()
args.log.parent.mkdir(parents=True,exist_ok=True)
log=args.log.open('w')
s=serial.Serial(port=None,baudrate=115200,timeout=0.1)
s.dtr=False;s.rts=False;s.port=args.port;s.open()
pattern=re.compile(rb'xv6:[^\r\n]*\$ ')
def receive(timeout=15,boot=False):
    data=bytearray();end=time.monotonic()+timeout
    while time.monotonic()<end:
        data.extend(s.read(4096))
        if pattern.search(data):break
        if b'BAREMETAL TRAP' in data or b'esp-xv6 panic:' in data:break
    text=data.decode(errors='replace');log.write(text);log.flush()
    shown=data
    if boot and b'esp-xv6 M2' in shown:shown=shown[shown.index(b'esp-xv6 M2'):]
    print(shown.decode(errors='replace'),end='',flush=True)
    assert pattern.search(data),'No native shell prompt'
    assert b'BAREMETAL TRAP' not in data and b'esp-xv6 panic:' not in data
    return bytes(data)
def command(cmd,expected=None):
    s.write(cmd.encode()+b'\r');s.flush();data=receive()
    if expected is not None:assert expected in data,(cmd,expected)
    if expected!=b'Command failed.':assert b'Command failed.' not in data,cmd
    return data
try:
    s.reset_input_buffer();HardReset(s)();boot=receive(boot=True)
    assert b'FreeRTOS is NOT linked or started.' in boot
    command('uname',b'no-FreeRTOS')
    command('tasks',b'xv6 scheduler: CPU0')
    for _ in range(3):command('schedtest',b'schedtest: PASS')
    command('selftest',b'selftest: PASS')
    command('mkdir /hil')
    command('write /hil/hello "native ESP32-CAM"')
    command('append /hil/hello "second line"')
    command('cat /hil/hello',b'native ESP32-CAM\r\nsecond line')
    command('ln /hil/hello /hil/link')
    command('stat /hil/link',b'links=2')
    command('rm /hil/hello')
    command('cat /hil/link',b'native ESP32-CAM')
    command('tasks',b'ZOMBIE')
    command('sleep 1000')
    before=command('uptime',b'ticks')
    idle=bytearray();end=time.monotonic()+12
    while time.monotonic()<end:idle.extend(s.read(4096))
    assert not idle,idle
    after=command('uptime',b'ticks')
    a=int(re.search(rb'(\d+) ticks',before).group(1));b=int(re.search(rb'(\d+) ticks',after).group(1))
    assert b-a>=1100,(a,b)
    command('reboot',b'esp-xv6 M2')
    command('ls /hil',b'Command failed.')
    command('schedtest',b'schedtest: PASS')
    command('selftest',b'selftest: PASS')
    result='\nNATIVE HARDWARE TEST PASSED\n';log.write(result);print(result,flush=True)
finally:
    log.close();s.close()

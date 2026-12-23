"""Press Flipper buttons over the USB CLI (for scripted on-device testing).

    .venv/bin/python tools/flipper_keys.py down ok right   # keys: up down left right ok back
"""
import sys
import time

import serial

s = serial.Serial("/dev/ttyACM0", 230400, timeout=1, write_timeout=3)
time.sleep(0.3)
s.read_all()
for k in sys.argv[1:]:
    for t in ("press", "short", "release"):
        s.write(f"input send {k} {t}\r".encode())
        time.sleep(0.06)
    time.sleep(0.35)
s.read_all()
s.close()

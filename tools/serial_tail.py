#!/usr/bin/env python3
"""Append the car's serial console to a file in real time (no reset).

serial_capture.py writes the file only when it finishes, which is useless for
watching a live device test. This one flushes every read, so the log can be
inspected while the car is being tested.
"""
import sys
import time

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM3"
seconds = float(sys.argv[2]) if len(sys.argv) > 2 else 600
out_path = sys.argv[3] if len(sys.argv) > 3 else "serial-live.log"

s = serial.Serial(port, 115200, timeout=0.2)
t0 = time.time()
with open(out_path, "ab", buffering=0) as fh:
    while time.time() - t0 < seconds:
        chunk = s.read(4096)
        if chunk:
            fh.write(chunk)
s.close()
print("tail finished")

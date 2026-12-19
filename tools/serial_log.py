"""Passive serial log -- open COMx and copy output to stdout. No reset.

The car is being tested in the field; the capture helper
(serial_capture.py) pulses RTS to reset it, which would kill a test run.
This script holds DTR/RTS inactive and only listens.

Usage: python tools/serial_log.py COM4 [seconds]
"""
import sys
import time

import serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM4"
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 3600.0

s = serial.Serial()
s.port = port
s.baudrate = 115200
s.timeout = 0.2
s.dtr = False
s.rts = False
s.open()

end = time.time() + secs
while time.time() < end:
    try:
        chunk = s.read(4096)
    except serial.SerialException as exc:
        sys.stderr.write("serial error: %r\n" % (exc,))
        break
    if chunk:
        sys.stdout.buffer.write(chunk)
        sys.stdout.flush()
s.close()

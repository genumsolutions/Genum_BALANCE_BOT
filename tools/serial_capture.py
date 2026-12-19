import sys, time, serial

port = sys.argv[1] if len(sys.argv) > 1 else "COM3"
secs = float(sys.argv[2]) if len(sys.argv) > 2 else 20.0

s = serial.Serial(port, 115200, timeout=0.2)
s.setDTR(False)
s.setRTS(True)      # hold EN low -> reset
time.sleep(0.15)
s.setRTS(False)     # release -> boot
end = time.time() + secs
buf = b""
while time.time() < end:
    chunk = s.read(4096)
    if chunk:
        buf += chunk
        sys.stdout.write(chunk.decode("utf-8", "replace"))
        sys.stdout.flush()
s.close()

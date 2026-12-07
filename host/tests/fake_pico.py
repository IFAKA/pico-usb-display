"""Fake Pico on a pty for offline checks of Link/viewer: prints the slave path, streams text + frames, logs input."""
import os, pty, struct, sys, time, tty
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
sys.path.insert(0, os.path.dirname(__file__))
from test_parser import packet
m, s = pty.openpty()
tty.setraw(s)
print(os.ttyname(s), flush=True)
os.set_blocking(m, False)
pl = bytes(range(256)) * 127
pl = pl[:240 * 135]
t0 = last = time.time(); n = 0
while time.time() - t0 < float(sys.argv[1]) if len(sys.argv) > 1 else 8:
    try:
        d = os.read(m, 4096)
        if d: print("RX", d.hex(), file=sys.stderr, flush=True)
    except BlockingIOError:
        pass
    data = memoryview(b"hello from fake\n" + packet(0, 0, 240, 135, n, pl)); n += 1
    while len(data):
        try:
            data = data[os.write(m, data):]
        except BlockingIOError:
            time.sleep(0.001)
    time.sleep(0.02)

"""Protocol parser, frame canvas and serial link for the Pico display bridge (see firmware/protocol.h)."""
import glob, os, select, struct, threading, time
import numpy as np

MAGIC = b"PXF1"
HDR = struct.Struct("<4sBBHHHIHH")  # 20 bytes
IN_SYNC = 0xA5
KEYS = {"w": 1, "a": 2, "s": 3, "d": 4, "up": 5, "down": 6, "left": 7, "right": 8, "space": 9, "enter": 10, "z": 11, "x": 12, "k": 13, "j": 14, "q": 15, "e": 16}
CMD_DEMO, CMD_FORMAT, CMD_SIZE, CMD_DELTA = 1, 2, 3, 4
SIZES = {0: (240, 135), 1: (320, 240)}


def key_msg(code, down):
    return bytes([IN_SYNC, 1, code, 1 if down else 0])


def cmd_msg(code, value):
    return bytes([IN_SYNC, 2, code, value])


class Parser:
    """Splits the byte stream into text lines and frame packets. Resyncs on any garbage."""

    def __init__(self):
        self.buf = bytearray()
        self.line = bytearray()
        self.packets = self.bad_header = self.bad_sum = self.junk = 0

    def _text(self, chunk, out):
        for b in chunk:
            if b == 10:
                if self.line:
                    t = self.line.decode("ascii", "replace")
                    if sum(c.isalnum() or c == " " for c in t) >= 0.7 * len(t):  # else: leftover pixel bytes
                        out.append(("text", t))
                    else:
                        self.junk += len(t)
                self.line.clear()
            elif 32 <= b < 127 and len(self.line) < 200:
                self.line.append(b)
            elif b != 13:
                self.junk += 1

    @staticmethod
    def _valid(h):
        _, typ, fmt, w, hh, _, plen, chk, _ = h
        return (typ in (0, 1, 2, 3) and fmt in (0, 1) and 0 < w <= 1024 and 0 < hh <= 1024 and plen <= 4 << 20
                and (typ == 0 and plen == w * hh * (fmt + 1) or typ != 0 and plen >= 8))

    def feed(self, data):
        """Returns a list of ('text', str) and ('packet', (type, fmt, w, h, seq), payload) events."""
        out, buf, pos = [], self.buf, 0
        buf += data
        while True:
            i = buf.find(MAGIC, pos)
            if i < 0:
                keep = len(buf)  # hold back only a trailing partial magic (split across reads)
                for k in (3, 2, 1):
                    if keep - k >= pos and bytes(buf[keep - k:]) == MAGIC[:k]:
                        keep -= k
                        break
                self._text(buf[pos:keep], out)
                pos = keep
                break
            if i > pos:
                self._text(buf[pos:i], out)
                pos = i
            if len(buf) - i < HDR.size:
                break
            h = HDR.unpack_from(buf, i)
            if (sum(buf[i:i + 16]) & 0xFFFF) ^ 0x5A5A != h[7] or not self._valid(h):
                self.bad_header += 1
                self.junk += 1
                pos = i + 1  # not a real packet: skip one byte and rescan
                continue
            end = i + HDR.size + h[6] + 4
            if len(buf) < end:
                break
            payload = bytes(buf[i + HDR.size:end - 4])
            want = struct.unpack_from("<I", buf, end - 4)[0]
            if int(np.frombuffer(payload, np.uint8).sum(dtype=np.uint64)) & 0xFFFFFFFF != want:
                self.bad_sum += 1
                pos = i + 4  # corrupt payload: drop it and look for the next magic
                continue
            self.packets += 1
            out.append(("packet", (h[1], h[2], h[3], h[4], h[5], h[8]), payload))
            pos = end
        del buf[:pos]
        return out


def frame_end(meta):
    """True when this packet completes a frame (every packet, except ROWS strips before the last one)."""
    return meta[0] != 2 or bool(meta[5] & 1)


def unpack(p, w, h, bpp):
    """Decode a PACKED payload (see firmware/protocol.h) into h*w*bpp bytes."""
    row = w * bpp
    buf = bytearray((h + 1) * row)  # row 0 is the black "row above" the picture
    pos, i, n_p = row, 0, len(p)
    end = (h + 1) * row
    while i < n_p and pos < end:
        c = p[i]
        n = (c & 63) + 1
        t = c >> 6
        if t == 0:
            m = n * bpp
            buf[pos:pos + m] = p[i + 1:i + 1 + m]
            i += 1 + m
        elif t == 1:
            n += 1
            m = n * bpp
            buf[pos:pos + m] = p[i + 1:i + 1 + bpp] * n
            i += 1 + bpp
        else:
            m = n * bpp
            buf[pos:pos + m] = buf[pos - row:pos - row + m]
            i += 1
        pos += m
    return bytes(buf[row:])


class Canvas:
    """Holds the current picture in the pico's native format and applies full/delta packets."""

    def __init__(self):
        self.raw = None  # (h, w, bpp) uint8
        self.fmt = 0
        self.delta_skipped = 0

    def apply(self, meta, payload):
        typ, fmt, w, h = meta[:4]
        bpp = fmt + 1
        a = np.frombuffer(payload, np.uint8)
        if typ == 3:
            self.raw = np.frombuffer(unpack(payload, w, h, bpp), np.uint8).reshape(h, w, bpp).copy()
            self.fmt = fmt
            return True
        if typ == 0:
            self.raw = a.reshape(h, w, bpp).copy()
            self.fmt = fmt
            return True
        if self.raw is None or self.raw.shape != (h, w, bpp):
            if typ != 2:
                self.delta_skipped += 1  # no matching keyframe yet
                return False
            self.raw = np.zeros((h, w, bpp), np.uint8)  # strips need no keyframe: start from black
            self.fmt = fmt
        o = 0
        while o + 8 <= len(a):
            x, y, rw, rh = struct.unpack_from("<4H", payload, o)
            o += 8
            n = rw * rh * bpp
            if x + rw > w or y + rh > h or o + n > len(a):
                return False
            self.raw[y:y + rh, x:x + rw] = a[o:o + n].reshape(rh, rw, bpp)
            o += n
        return True

    def rgb(self):
        r = self.raw
        if r is None:
            return None
        if self.fmt == 0:
            return _LUT332[r[..., 0]]
        v = r[..., 0].astype(np.uint16) | (r[..., 1].astype(np.uint16) << 8)
        out = np.empty(r.shape[:2] + (3,), np.uint8)
        for k, (sh, m) in enumerate(((11, 31), (5, 63), (0, 31))):
            c = ((v >> sh) & m).astype(np.uint16)
            out[..., k] = (c * 255 // m).astype(np.uint8)
        return out


def _lut332():
    c = np.arange(256)
    r, g, b = (c >> 5) & 7, (c >> 2) & 7, c & 3
    return np.stack([r * 255 // 7, g * 255 // 7, b * 255 // 3], axis=1).astype(np.uint8)


_LUT332 = _lut332()


def find_port(explicit=None):
    if explicit:
        return explicit
    ports = sorted(glob.glob("/dev/cu.usbmodem*"))
    return ports[0] if ports else None


class Link:
    """Serial connection with auto-reconnect. A reader thread calls on_event(event) for every parsed event."""

    def __init__(self, port=None, on_event=None, config=()):
        self.port, self.on_event, self.config = port, on_event, list(config)
        self.ser = None
        self.parser = Parser()
        self.rx_bytes = 0
        self.connected = False
        self._stop = False
        self._wlock = threading.Lock()
        self.thread = threading.Thread(target=self._run, daemon=True)

    def start(self):
        self.thread.start()
        return self

    def stop(self):
        self._stop = True

    def send(self, data):
        with self._wlock:
            if self.ser:
                try:
                    self.ser.write(data)
                except Exception:
                    pass

    def _open(self):
        import serial
        p = find_port(self.port)
        if not p:
            return None
        s = serial.Serial(p, 115200, timeout=0, write_timeout=1)
        try:
            s.dtr = True  # the Pico only sends while DTR is up (pyserial raises it on open too)
        except OSError:
            pass
        return s

    def _run(self):
        while not self._stop:
            try:
                self.ser = self._open()
            except Exception:
                self.ser = None
            if not self.ser:
                time.sleep(0.5)
                continue
            self.parser = Parser()
            self.connected = True
            time.sleep(0.2)
            for m in self.config:
                self.send(m)
            fd = self.ser.fileno()
            try:
                while not self._stop:
                    if not select.select([fd], [], [], 0.2)[0]:
                        continue
                    d = os.read(fd, 1 << 17)
                    if not d:
                        raise OSError("closed")
                    self.rx_bytes += len(d)
                    for ev in self.parser.feed(d):
                        if self.on_event:
                            self.on_event(ev)
            except Exception:
                pass
            self.connected = False
            try:
                self.ser.close()
            except Exception:
                pass
            self.ser = None
            time.sleep(0.5)


def hid_msg(code, down):
    return bytes([IN_SYNC, 3, code & 255, 1 if down else 0])


def mouse_msg(dx, dy):
    return bytes([IN_SYNC, 4, dx & 255, dy & 255])


def mbtn_msg(b, down):
    return bytes([IN_SYNC, 5, b, 1 if down else 0])


def wheel_msg(n):
    return bytes([IN_SYNC, 6, n & 255, 0])

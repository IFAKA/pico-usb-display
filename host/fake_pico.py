#!/usr/bin/env python3
"""FAKE Pico on a pseudo-terminal, for trying the viewer without hardware.
Speaks the real protocol (frames, delta, keys, commands) but its speed is the Mac's, NOT USB's.
Usage: fake_pico.py PORTFILE   (writes the pty path to PORTFILE, runs until killed)"""
import os, pty, select, struct, sys, time, tty
import numpy as np
from pdlink import _LUT332, IN_SYNC

FPS_CAP = 30
SIZES = {0: (240, 135), 1: (320, 240)}


def packet(typ, fmt, w, h, seq, payload, flags=0):
    hd = struct.pack("<4sBBHHHI", b"PXF1", typ, fmt, w, h, seq, len(payload))
    hd += struct.pack("<HH", (sum(hd) & 0xFFFF) ^ 0x5A5A, flags)
    s = int(np.frombuffer(payload, np.uint8).sum(dtype=np.uint64)) & 0xFFFFFFFF
    return hd + payload + struct.pack("<I", s)


def wr(m, data):
    data = memoryview(data)
    while len(data):
        try:
            data = data[os.write(m, data):]
        except BlockingIOError:
            time.sleep(0.001)


def to565(img):
    rgb = _LUT332[img].astype(np.uint16)
    v = ((rgb[..., 0] & 0xF8) << 8) | ((rgb[..., 1] & 0xFC) << 3) | (rgb[..., 2] >> 3)
    return v.astype("<u2").view(np.uint8).reshape(img.shape + (2,))


def bars(w, h):
    img = np.full((h, w), 0x25, np.uint8)
    cols = [0xFF, 0xFC, 0x1F, 0x1C, 0xE3, 0xE0, 0x03, 0x00]
    for i, c in enumerate(cols):
        img[: h * 2 // 3, i * w // 8:(i + 1) * w // 8] = c
    img[h * 2 // 3:h * 2 // 3 + h // 8] = (np.arange(w) * 255 // w).astype(np.uint8)
    return img


def delta_payload(prev, cur, bpp):
    h, w = cur.shape[:2]
    out, T = [], 8
    for ty in range(0, h, T):
        row = np.any(prev[ty:ty + T] != cur[ty:ty + T], axis=(0, 2))
        tiles = np.add.reduceat(row.astype(np.int32), np.arange(0, w, T)) > 0
        tx = 0
        while tx < len(tiles):
            if not tiles[tx]:
                tx += 1
                continue
            s = tx
            while tx < len(tiles) and tiles[tx]:
                tx += 1
            x0, x1, y1 = s * T, min(tx * T, w), min(ty + T, h)
            out.append(struct.pack("<4H", x0, ty, x1 - x0, y1 - ty) + cur[ty:y1, x0:x1].tobytes())
    return b"".join(out)


def main():
    m, s = pty.openpty()
    tty.setraw(s)
    open(sys.argv[1], "w").write(os.ttyname(s))
    os.set_blocking(m, False)
    cfg = {"demo": 0, "fmt": 0, "size": 0, "delta": 0}
    keys, sq, sqcol = set(), [100.0, 60.0], 0xFC
    seq = frame = 0
    prev, since_key, rx = None, 0, bytearray()
    t_last = t_fps = time.time()
    nf = nb = 0
    while True:
        r, _, _ = select.select([m], [], [], 0)
        if r:
            try:
                rx += os.read(m, 4096)
            except OSError:
                time.sleep(0.2)
        while len(rx) >= 4:
            if rx[0] != IN_SYNC:
                del rx[0]
                continue
            _, kind, code, val = rx[:4]
            del rx[:4]
            if kind == 2:
                cfg[{1: "demo", 2: "fmt", 3: "size", 4: "delta"}.get(code, "x")] = val
                prev = None
            elif val:
                keys.add(code)
                if code == 9:
                    sqcol = (sqcol * 5 + 0x31) & 0xFF | 0x40
                if code == 10:
                    sq[:] = [100.0, 60.0]
            else:
                keys.discard(code)
        now = time.time()
        if cfg["demo"] == 0:
            if now - t_fps >= 1:
                t_fps = now
                wr(m, f"FAKE pico, uptime {int(now)} s\n".encode())
            time.sleep(0.02)
            continue
        w, h = SIZES[cfg["size"]]
        dt, t_last = now - t_last, now
        if cfg["demo"] == 1:
            img = bars(w, h)
        elif cfg["demo"] in (2, 5):
            img = ((np.arange(w) * 2)[None, :] + np.arange(h)[:, None] + frame * 3).astype(np.uint8)
        elif cfg["demo"] == 3:
            v = 90 * dt
            sq[1] += v * ((3 in keys or 6 in keys) - (1 in keys or 5 in keys))
            sq[0] += v * ((4 in keys or 8 in keys) - (2 in keys or 7 in keys))
            sq[0] = min(max(sq[0], 0), w - 16)
            sq[1] = min(max(sq[1], 0), h - 16)
            img = np.full((h, w), 0x25, np.uint8)
            img[::20, :] = 0x6D
            img[:, ::20] = 0x6D
            img[int(sq[1]):int(sq[1]) + 16, int(sq[0]):int(sq[0]) + 16] = sqcol
        else:
            img = bars(w, h)
            rx_, ry_ = w - 24, h - 40
            px, py = (frame * 2) % (2 * rx_), frame % (2 * ry_)
            px, py = (2 * rx_ - px if px > rx_ else px), (2 * ry_ - py if py > ry_ else py)
            img[py:py + 24, px:px + 24] = 0xFF
            img[py + 4:py + 20, px + 4:px + 20] = 0xE0
        cur = (to565(img) if cfg["fmt"] else img[..., None]).copy()
        fmt, bpp = cfg["fmt"], cfg["fmt"] + 1
        if cfg["demo"] == 5:  # strips of 16 rows, like display_send_rows()
            data = b""
            for y0 in range(0, h, 16):
                rows = min(16, h - y0)
                data += packet(2, fmt, w, h, seq & 0xFFFF, struct.pack("<4H", 0, y0, w, rows) + cur[y0:y0 + rows].tobytes(),
                               1 if y0 + rows >= h else 0)
                seq += 1
            prev, since_key = None, 0
        elif cfg["delta"] and prev is not None and prev.shape == cur.shape and since_key < 60:
            pl = delta_payload(prev, cur, bpp)
            data = packet(1, fmt, w, h, seq & 0xFFFF, pl) if len(pl) < cur.size else packet(0, fmt, w, h, seq & 0xFFFF, cur.tobytes())
            since_key += 1
        else:
            data, since_key = packet(0, fmt, w, h, seq & 0xFFFF, cur.tobytes()), 0
        wr(m, data)
        prev, seq, frame = cur, seq + 1, frame + 1
        nf += 1
        if now - t_fps >= 1:
            wr(m, f"FAKE fps={nf} (not USB)\n".encode())
            t_fps, nf = now, 0
        time.sleep(max(0, 1 / FPS_CAP - (time.time() - now)))


if __name__ == "__main__":
    main()

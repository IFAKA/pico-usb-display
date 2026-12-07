"""Offline tests for the parser/canvas (no Pico needed): run ./test.sh"""
import os, random, struct, sys
sys.path.insert(0, os.path.join(os.path.dirname(__file__), ".."))
import numpy as np
from pdlink import Parser, Canvas, HDR, frame_end


def packet(typ, fmt, w, h, seq, payload, bad_sum=False, flags=0):
    hd = struct.pack("<4sBBHHHI", b"PXF1", typ, fmt, w, h, seq, len(payload))
    hd += struct.pack("<HH", (sum(hd) & 0xFFFF) ^ 0x5A5A, flags)
    s = sum(payload) & 0xFFFFFFFF
    return hd + payload + struct.pack("<I", (s + 1) & 0xFFFFFFFF if bad_sum else s)


def frames(p, data, chunk):
    out = []
    for i in range(0, len(data), chunk):
        out += [e for e in p.feed(data[i:i + chunk]) if e[0] == "packet"]
    return out


def test_roundtrip_any_chunking():
    pl = bytes(random.randrange(256) for _ in range(240 * 135))
    data = b"hello\n" + packet(0, 0, 240, 135, 1, pl) + b"x\n" + packet(0, 0, 240, 135, 2, pl)
    for chunk in (1, 7, 64, 4096, len(data)):
        got = frames(Parser(), data, chunk)
        assert len(got) == 2 and got[0][2] == pl, chunk


def test_resync_midstream_and_corruption():
    pl = bytes(range(256)) * 126 + bytes(144)  # 240*135 = 32400
    pl = pl[:240 * 135]
    good = packet(0, 0, 240, 135, 1, pl)
    data = good[5000:] + packet(0, 0, 240, 135, 2, pl, bad_sum=True) + b"PXF1garbage" + good + good[:100] + good
    p = Parser()
    got = frames(p, data, 1000)
    assert len(got) == 2, len(got)  # 2 intact; bad-sum, junk and truncated ones are dropped
    assert p.bad_sum >= 2


def test_text_lines():
    p = Parser()
    ev = p.feed(b"one\ntwo\nthr") + p.feed(b"ee\n")
    assert [e[1] for e in ev] == ["one", "two", "three"]


def test_delta_and_rgb():
    c = Canvas()
    full = bytes(240 * 135)
    assert c.apply((1, 0, 240, 135, 0), b"") is False  # delta before keyframe is ignored
    c.apply((0, 0, 240, 135, 1), full)
    rect = struct.pack("<4H", 8, 16, 16, 8) + bytes([0xE0]) * (16 * 8)
    assert c.apply((1, 0, 240, 135, 2), rect)
    assert c.raw[16, 8, 0] == 0xE0 and c.raw[15, 8, 0] == 0 and c.raw[23, 23, 0] == 0xE0 and c.raw[24, 8, 0] == 0
    assert tuple(c.rgb()[16, 8]) == (255, 0, 0)
    c.apply((0, 1, 2, 1, 3), struct.pack("<2H", 0xF800, 0x001F))
    assert tuple(c.rgb()[0, 0]) == (255, 0, 0) and tuple(c.rgb()[0, 1]) == (0, 0, 255)


def test_rows_strips_without_keyframe():
    w, h = 240, 135
    img = np.arange(w * h, dtype=np.uint32).astype(np.uint8).reshape(h, w)
    data, ends = b"", 0
    for y0 in range(0, h, 16):
        rows = min(16, h - y0)
        pl = struct.pack("<4H", 0, y0, w, rows) + img[y0:y0 + rows].tobytes()
        data += packet(2, 0, w, h, y0, pl, flags=1 if y0 + rows >= h else 0)
    c, p = Canvas(), Parser()
    for kind, meta, pl in [e for e in p.feed(data) if e[0] == "packet"]:
        assert c.apply(meta, pl)
        ends += frame_end(meta)
    assert ends == 1 and np.array_equal(c.raw[..., 0], img)


if __name__ == "__main__":
    for n, f in list(globals().items()):
        if n.startswith("test_"):
            f()
            print("ok", n)

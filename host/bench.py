#!/usr/bin/env python3
"""Headless benchmark on the real Pico: measures frames/s and MB/s per configuration, writes BENCH_RESULTS.md."""
import argparse, sys, time
from pdlink import *

CONFIGS = [  # name, demo, fmt(0/1), size(0/1), delta
    ("(a) 240x135 16-bit, full frames", 2, 1, 0, 0),
    ("(b) 240x135 8-bit, full frames", 2, 0, 0, 0),
    ("(c) 320x240 8-bit, full frames", 2, 0, 1, 0),
    ("(d1) sprite scene 240x135 8-bit, full", 4, 0, 0, 0),
    ("(d2) sprite scene 240x135 8-bit, delta", 4, 0, 0, 1),
    ("(e1) sprite scene 320x240 8-bit, full", 4, 0, 1, 0),
    ("(e2) sprite scene 320x240 8-bit, delta", 4, 0, 1, 1),
    ("(g) rows streaming 240x135 8-bit, no frame buffer", 5, 0, 0, 0),
    ("(f1) sprite scene 240x135 16-bit, full", 4, 1, 0, 0),
    ("(f2) sprite scene 240x135 16-bit, delta", 4, 1, 0, 1),
]


def measure(link, cfg, secs, warm):
    _, demo, fmt, size, delta = cfg
    st = {"n": 0, "b": 0, "pico": ""}

    def on_event(ev):
        if ev[0] == "packet":
            st["n"] += frame_end(ev[1])
            st["b"] += len(ev[2])
        elif ev[1].startswith("PICO"):
            st["pico"] = ev[1]
    link.on_event = on_event
    for m in (cmd_msg(CMD_DEMO, 0), cmd_msg(CMD_FORMAT, fmt), cmd_msg(CMD_SIZE, size),
              cmd_msg(CMD_DELTA, delta), cmd_msg(CMD_DEMO, demo)):
        link.send(m)
    time.sleep(warm)
    n0, b0, r0, t0 = st["n"], st["b"], link.rx_bytes, time.time()
    time.sleep(secs)
    dt = time.time() - t0
    n, pb, rb = st["n"] - n0, st["b"] - b0, link.rx_bytes - r0
    p = link.parser
    return {"fps": n / dt, "payload_mbs": pb / dt / 1e6, "wire_mbs": rb / dt / 1e6,
            "bad": p.bad_sum + p.bad_header, "pico": st["pico"]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port")
    ap.add_argument("--secs", type=float, default=10)
    ap.add_argument("--out", default="BENCH_RESULTS.md")
    a = ap.parse_args()
    link = Link(a.port, None, []).start()
    print("waiting for the Pico...", flush=True)
    while not link.connected:
        time.sleep(0.2)
    time.sleep(0.5)
    rows = []
    for c in CONFIGS:
        r = measure(link, c, a.secs, 2.0)
        rows.append((c[0], r))
        print(f"{c[0]:42s} {r['fps']:6.1f} fps  {r['wire_mbs']:.3f} MB/s on the wire  bad={r['bad']}", flush=True)
    link.send(cmd_msg(CMD_DEMO, 0))
    with open(a.out, "w") as f:
        f.write(f"# Measured on the real Pico 2 W, {time.strftime('%Y-%m-%d %H:%M')}, {a.secs:.0f} s per row, headless reader\n\n")
        f.write("| Config | fps | MB/s on the wire (incl. headers) | MB/s payload | bad packets |\n|---|---|---|---|---|\n")
        for n, r in rows:
            f.write(f"| {n} | {r['fps']:.1f} | {r['wire_mbs']:.3f} | {r['payload_mbs']:.3f} | {r['bad']} |\n")
    print("wrote", a.out)


if __name__ == "__main__":
    main()

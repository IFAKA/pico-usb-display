#!/usr/bin/env python3
"""Pico display viewer: shows frames from the Pico, sends key presses back.
  viewer.py --text            console only: print the text lines the Pico sends (milestone 1)
  viewer.py --demo 1          window; demo 1 bars, 2 pattern, 3 square (keys), 4 sprite, 5 pattern streamed as strips
Options: --fmt 8|16  --size 240x135|320x240  --delta  --port /dev/cu.usbmodemXXXX  --scale N
"""
import argparse, sys, threading, time
from pdlink import *

SIZE_ARG = {"240x135": 0, "320x240": 1}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--text", action="store_true")
    ap.add_argument("--demo", type=int, default=3)
    ap.add_argument("--fmt", type=int, choices=(8, 16), default=8)
    ap.add_argument("--size", choices=list(SIZE_ARG), default="240x135")
    ap.add_argument("--delta", action="store_true")
    ap.add_argument("--port")
    ap.add_argument("--scale", type=int, default=0)
    ap.add_argument("--game", action="store_true", help="send every key (HID), the mouse and the wheel; Esc does not quit")
    a = ap.parse_args()

    demo = 0 if a.text else a.demo
    cfg = [cmd_msg(CMD_DEMO, demo), cmd_msg(CMD_FORMAT, 1 if a.fmt == 16 else 0),
           cmd_msg(CMD_SIZE, SIZE_ARG[a.size]), cmd_msg(CMD_DELTA, int(a.delta))]
    # demo is sent last so format/size are already set when frames start
    cfg = cfg[1:] + cfg[:1]

    if a.text:
        def on_event(ev):
            if ev[0] == "text":
                print(ev[1], flush=True)
        link = Link(a.port, on_event, cfg).start()
        print("waiting for the Pico (Ctrl+C to quit)...", flush=True)
        try:
            while True:
                time.sleep(1)
        except KeyboardInterrupt:
            return

    import pygame
    canvas, lock = Canvas(), threading.Lock()
    stat = {"frames": 0, "bytes": 0, "fps": 0.0, "mbs": 0.0, "pico": ""}

    def on_event(ev):
        if ev[0] == "text":
            print(ev[1], flush=True)
            if ev[1].startswith("PICO"):
                stat["pico"] = ev[1]
        else:
            with lock:
                canvas.apply(ev[1], ev[2])
            stat["frames"] += frame_end(ev[1])
            stat["bytes"] += len(ev[2]) + 24

    link = Link(a.port, on_event, cfg).start()
    pygame.init()
    keymap = {pygame.K_w: "w", pygame.K_a: "a", pygame.K_s: "s", pygame.K_d: "d", pygame.K_UP: "up",
              pygame.K_DOWN: "down", pygame.K_LEFT: "left", pygame.K_RIGHT: "right",
              pygame.K_SPACE: "space", pygame.K_RETURN: "enter", pygame.K_KP_ENTER: "enter",
              pygame.K_z: "z", pygame.K_x: "x", pygame.K_k: "k", pygame.K_j: "j", pygame.K_q: "q", pygame.K_e: "e"}
    grabbed = False

    def grab(on):
        nonlocal grabbed
        grabbed = on
        pygame.event.set_grab(on); pygame.mouse.set_visible(not on)
        if on: pygame.mouse.get_rel()

    win, wsize, clock = None, None, pygame.time.Clock()
    t0, f0, b0 = time.time(), 0, 0
    title = ""
    while True:
        for e in pygame.event.get():
            if e.type == pygame.QUIT or (e.type == pygame.KEYDOWN and e.key == pygame.K_ESCAPE and not a.game):
                link.stop()
                return
            if a.game:
                if e.type in (pygame.KEYDOWN, pygame.KEYUP) and 0 < getattr(e, "scancode", 0) < 256:
                    link.send(hid_msg(e.scancode, e.type == pygame.KEYDOWN))
                    if e.type == pygame.KEYDOWN and e.key == pygame.K_ESCAPE:
                        grab(False)
                elif e.type == pygame.MOUSEBUTTONDOWN and not grabbed and e.button in (1, 2, 3):
                    grab(True)  # this click only captures the mouse
                elif e.type in (pygame.MOUSEBUTTONDOWN, pygame.MOUSEBUTTONUP) and grabbed and e.button in (1, 2, 3):
                    link.send(mbtn_msg({1: 0, 3: 1, 2: 2}[e.button], e.type == pygame.MOUSEBUTTONDOWN))
                elif e.type == pygame.MOUSEWHEEL and e.y:
                    link.send(wheel_msg(max(-127, min(127, e.y))))
                continue
            if e.type in (pygame.KEYDOWN, pygame.KEYUP) and e.key in keymap:
                link.send(key_msg(KEYS[keymap[e.key]], e.type == pygame.KEYDOWN))
        if a.game and grabbed:
            dx, dy = pygame.mouse.get_rel()
            while dx or dy:
                sx, sy = max(-127, min(127, dx)), max(-127, min(127, dy))
                link.send(mouse_msg(sx, sy)); dx -= sx; dy -= sy
        with lock:
            rgb = canvas.rgb()
        if rgb is not None:
            h, w = rgb.shape[:2]
            sc = a.scale or max(1, min(960 // w, 720 // h))
            if wsize != (w, h, sc):
                win, wsize = pygame.display.set_mode((w * sc, h * sc)), (w, h, sc)
            surf = pygame.image.frombuffer(rgb.tobytes(), (w, h), "RGB")
            win.blit(pygame.transform.scale(surf, (w * sc, h * sc)) if sc > 1 else surf, (0, 0))
            pygame.display.flip()
        elif win is None:
            win = pygame.display.set_mode((480, 270))
        now = time.time()
        if now - t0 >= 1.0:
            stat["fps"] = (stat["frames"] - f0) / (now - t0)
            stat["mbs"] = (stat["bytes"] - b0) / (now - t0) / 1e6
            t0, f0, b0 = now, stat["frames"], stat["bytes"]
            sz = f" {wsize[0]}x{wsize[1]}" if wsize else ""
            state = "" if link.connected else " [waiting for Pico]"
            title = f"{stat['fps']:.1f} fps  {stat['mbs']:.2f} MB/s{sz}{state}"
            pygame.display.set_caption(title)
        clock.tick(120)


if __name__ == "__main__":
    main()

"""Scripts for run_test.ps1, played by simulated hands: play_test.py reload <weapon> | shells <weapon> <rounds> | point | menu | back"""
import math
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
GUN = (0.16, -0.18, -0.42)
TRIGGER, GRIP, A, B, UP = 0, 1, 2, 3, 4
events, t, shots = [], 0.05, []


def right(*buttons, pitch=0.0, yaw=0.0, hold=0.17):
    global t
    events.append(f"{t:.2f}:R {GUN[0]} {GUN[1]} {GUN[2]} {pitch:.2f} {yaw:.2f} " + " ".join(map(str, buttons)))
    t += hold


def left(p, *buttons, pitch=90, yaw=0, hold=0.2):
    global t
    events.append(f"{t:.2f}:L {p[0]:.4f} {p[1]:.4f} {p[2]:.4f} {pitch} {yaw} " + " ".join(map(str, buttons)))
    t += hold


def tap(*buttons, **k):
    right(*buttons, **k)
    right(**{a: b for a, b in k.items() if a != "hold"})


def capture():
    global t
    shots.append(f"{t:.2f}")
    t += 0.02


def reload(weapon):
    d = (ROOT / "assets/weapons" / f"{weapon}.owm").read_bytes()
    v = struct.unpack("<13f", d[44:96])
    top, well, hold, slide, travel = v[0:3], v[3:6], v[6:9], v[9:12], v[12]
    out = [w - q for w, q in zip(well, top)]
    depth = math.sqrt(sum(c * c for c in out))
    at = lambda p, k=0.0, back=0.0: [g + c + o / depth * k for g, c, o in zip(GUN, p, out)][:2] + [GUN[2] + p[2] + out[2] / depth * k + back]
    capture()
    tap(A)                                                        # drop it with rounds left
    capture()
    belt = (-0.2, -0.6, -0.15)
    left(belt)
    left(belt, GRIP)
    left(at(hold, depth + 0.02), GRIP)
    capture()
    left(at(hold, 0.005), GRIP)
    left(at(hold, 0.005))
    capture()
    right(TRIGGER, hold=0.1)
    right()
    capture()


def empty(weapon, rounds):
    """Shoot it empty, fetch a magazine, seat it, pull the locked slide, shoot again."""
    d = (ROOT / "assets/weapons" / f"{weapon}.owm").read_bytes()
    v = struct.unpack("<13f", d[44:96])
    top, well, hold, slide, travel = v[0:3], v[3:6], v[6:9], v[9:12], v[12]
    out = [w - q for w, q in zip(well, top)]
    depth = math.sqrt(sum(c * c for c in out))
    at = lambda p, k=0.0, back=0.0: [g + c + o / depth * k for g, c, o in zip(GUN, p, out)][:2] + [GUN[2] + p[2] + out[2] / depth * k + back]
    for _ in range(int(rounds)):
        right(TRIGGER, hold=0.15)
        right(hold=0.3)
    capture()
    belt = (-0.2, -0.6, -0.15)
    tap(A)
    left(belt)
    left(belt, GRIP)
    left(at(hold, depth + 0.02), GRIP)
    left(at(hold, 0.005), GRIP)
    left(at(hold, 0.005))
    left(at(slide, 0, travel))
    capture()
    left(at(slide, 0, travel), GRIP)
    left(at(slide, 0, travel + 0.01), GRIP)
    left(at(slide, 0, travel + 0.01))
    left(belt)
    capture()
    right(TRIGGER, hold=0.12)
    capture()
    right()


def shells(weapon, rounds, count=2):
    """Shoot a shotgun empty, push single shells into the tube, work the pump or handle, shoot again."""
    d = (ROOT / "assets/weapons" / f"{weapon}.owm").read_bytes()
    v = struct.unpack("<13f", d[44:96])
    hold, slide, travel = v[6:9], v[9:12], v[12]
    at = lambda p, back=0.0, up=0.0: [GUN[0] + p[0], GUN[1] + p[1] + up, GUN[2] + p[2] + back]
    for _ in range(int(rounds)):
        right(TRIGGER, hold=0.15)
        right(hold=0.75)
    capture()
    belt = (-0.2, -0.6, -0.15)
    for _ in range(int(count)):
        left(belt)
        left(belt, GRIP)
        left(at(hold, 0.07, -0.19), GRIP)
        capture()                                                 # shell in the hand, under the gun
        left(at(hold, 0.02, -0.09), GRIP, hold=0.08)
        capture()                                                 # going in
        left(at(hold, 0.02, -0.09), GRIP, hold=0.3)
        left(at(hold, 0.02, -0.09))
    left(at(slide, 0, -0.03), pitch=0)
    left(at(slide, 0, -0.03), GRIP, pitch=0)
    capture()
    left(at(slide, travel + 0.01, -0.03), GRIP, pitch=0)
    capture()                                                     # pulled back
    left(at(slide, travel + 0.01, -0.03), pitch=0)
    left(belt)
    right(TRIGGER, hold=0.12)
    capture()
    right(hold=1)
    capture()


def early(weapon, rounds):
    """Shoot it empty, take a clip before the old one is out, drop that, let the new one snap in from a little
    further away, and rack the slide with a hand that comes from above."""
    d = (ROOT / "assets/weapons" / f"{weapon}.owm").read_bytes()
    v = struct.unpack("<13f", d[44:96])
    top, well, hold, slide, travel = v[0:3], v[3:6], v[6:9], v[9:12], v[12]
    out = [w - q for w, q in zip(well, top)]
    depth = math.sqrt(sum(c * c for c in out))
    at = lambda p, k=0.0, back=0.0, up=0.0: [GUN[0] + p[0] + out[0] / depth * k, GUN[1] + p[1] + out[1] / depth * k + up,
                                             GUN[2] + p[2] + out[2] / depth * k + back]
    for _ in range(int(rounds)):
        right(TRIGGER, hold=0.15)
        right(hold=0.3)
    belt = (-0.2, -0.6, -0.15)
    left(belt)
    left(belt, GRIP, hold=0.4)
    left((-0.1, -0.4, -0.35), GRIP, hold=0.3)
    capture()                                                     # both magazines are there
    tap(A)
    left(at(hold, depth + 0.07), GRIP, hold=0.4)                  # not pushed any further
    capture()                                                     # it went in by itself
    left(at(slide, 0, travel, 0.10))
    left(at(slide, 0, travel, 0.10), GRIP, hold=0.3)
    capture()                                                     # the glove is on the slide, not 10 cm above
    left(at(slide, 0, travel + 0.02, 0.10), GRIP, hold=0.3)
    left(at(slide, 0, travel + 0.02, 0.10), hold=0.3)
    capture()
    right(TRIGGER, hold=0.12)
    capture()
    right()


def shoot(count, hold=0.12, gap=0.5):
    """Shots, with a picture during each; run with effect_time=30 to see the flash and the slide."""
    for _ in range(int(count)):
        right(TRIGGER, hold=float(hold))
        capture()
        right(hold=float(gap))


def point():
    capture()
    tap(A)                                                        # on screen: nothing may happen
    t0 = 0.4
    right(hold=t0)
    capture()
    tap(A, yaw=75)                                                # off screen: the game reloads
    for _ in range(6):                                            # none of the game's own arms may show
        right(hold=0.12)
        capture()
    right(hold=1.2)
    capture()


def pause():
    capture()
    for _ in range(2):
        tap(B)
        right(hold=1.2)
        capture()
        tap(B)
        right(hold=1.2)
        capture()


def menu():
    def aim(row, x=0.0, height=60):
        y = -0.1 + (0.5 - (140 + row * height + 30) / 960) * 2 * 0.62 * 960 / 1024
        d = (x - GUN[0], y - GUN[1], -1.4 - GUN[2])
        return dict(yaw=math.degrees(math.atan2(-d[0], -d[2])), pitch=math.degrees(math.atan2(d[1], math.hypot(d[0], d[2]))))
    belt = (-0.2, -0.3, -0.2)
    left(belt)
    capture()
    left(belt, B)
    left(belt)
    capture()
    tap(TRIGGER, **aim(0))                                        # reload by hand
    capture()
    tap(TRIGGER, **aim(1))                                        # crosshair: on the target
    capture()
    tap(TRIGGER, **aim(9))                                        # controls
    tap(TRIGGER, **aim(1, height=60))                             # reload: wants a button
    capture()
    tap(UP, **aim(1, height=60))                                  # taken by change weapon: they swap
    capture()
    tap(TRIGGER, **aim(10, height=60))                            # back
    tap(TRIGGER, **aim(11))                                       # back to the game
    right(hold=0.5)
    capture()


def back():
    """The free hand clicks in the menu, B on the gun hand goes back a page and closes it, then a shot."""
    at = (-0.2, -0.2, -0.3)
    def row(n):
        y = -0.1 + (0.5 - (140 + n * 60 + 30) / 960) * 2 * 0.62 * 960 / 1024
        d = (0 - at[0], y - at[1], -1.4 - at[2])
        return dict(yaw=math.degrees(math.atan2(-d[0], -d[2])), pitch=math.degrees(math.atan2(d[1], math.hypot(d[0], d[2]))))
    left(at)
    left(at, B)
    left(at)
    left(at, hold=1)                                              # the game's own pause menu loads
    for n in (1, 9):                                              # crosshair, controls
        left(at, **row(n))
        left(at, TRIGGER, **row(n))
        left(at, **row(n))
    capture()
    tap(B)
    capture()
    tap(B)
    right(hold=0.5)
    tap(TRIGGER)
    capture()


if sys.argv[-1] == "trigger":   # grab with the trigger in place of the grip
    GRIP = TRIGGER
    sys.argv.pop()
{"reload": reload, "point": point, "menu": menu, "pause": pause, "empty": empty, "early": early, "shells": shells, "shoot": shoot, "back": back}[sys.argv[1]](*sys.argv[2:])
print(",".join(shots) + "|" + ";".join(["0.02:none", "0.02:R 0.16 -0.18 -0.42 0 0"] + events))

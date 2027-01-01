"""Original weapon models for overkill-vr, one function each. See kit.py for the axes."""
import math
import random

from kit import (action, arc, box, cut, empty, extrude, flame, grip, guard, hoop, lathe, moving, oval, part, pebbles, plate, ribs,
                 ring, rod, screw, strap, taper, trace, trigger, tube)


def magazine_rounds(y, z, radius, length):
    """The two uppermost rounds, lying in the lips of a magazine."""
    for i in range(2):
        lathe(f"loaded{i}", [(y, 0), (y, radius), (y + length * 0.72, radius), (y + length * 0.86, radius * 0.72),
                             (y + length, 0)], "brass", (-1) ** i * radius * 0.45, z - i * radius * 1.7, 18)


# ---- pistols ----------------------------------------------------------------

def magnum():
    desert_pistol("stainless", "sight_black", "grip_rubber")


def gold_magnum():
    desert_pistol("gold", "bright", "ivory")


def desert_pistol(metal, small, handle):
    """Big gas-operated automatic: fixed barrel, slide with long side arms, wraparound rubber handle."""
    t = trace(0.1748, 451, 504)
    bore = t.at(0, 124)[1]
    # frame: tang, front strap with a flared foot, and the guard with its hooked front
    plate("frame", t([(20, 312, 6), (70, 288, 20), (165, 264), (1400, 264), (1400, 297, 4), (950, 297, 60), (860, 324, 10),
                      (610, 324, 30), (572, 400, 40), (592, 478, 24), (548, 515, 45), (505, 795, 40), (536, 866, 8),
                      (526, 880, 4), (162, 880, 20), (130, 850, 8), (130, 826), (232, 480), (252, 440, 30), (222, 370, 50),
                      (150, 318, 60)]), 25, metal, bevel=2.6, segments=4)
    outer = t([(560, 322), (950, 292, 60), (850, 350, 70), (820, 420, 30), (826, 500, 12), (800, 504, 10),
                             (640, 504, 70), (570, 478, 20)])
    hole = t([(655, 325, 30), (735, 325, 40), (790, 365, 20), (801, 400, 20), (797, 484, 14), (690, 488, 40), (625, 468, 40),
              (584, 405, 40), (595, 360, 40)])
    hoop("guard", outer, hole, 14, metal, bevel=1.4)
    strap("trigger", t([(650, 318), (634, 355, 40), (610, 405, 60), (625, 450, 40), (650, 476)]), 8, 4.4, metal, bevel=1.2)
    # slide: block over the breech, then an arm along each side of the barrel
    with part("slide"):
        plate("slide", t([(165, 271), (176, 205), (206, 108, 30), (240, 73, 14), (400, 73, 20), (448, 58, 14), (668, 58, 8),
                          (672, 150, 30), (694, 205, 16), (1407, 205, 2), (1407, 271)]), 31, metal, bevel=2.4, segments=4)
        dark = t([(190, 196), (655, 196), (632, 268), (172, 268)])
        plate("serration_floor", dark, 31.2, "steel", bevel=0)
        for i in range(19):
            x = 184 + i * 24.5
            plate(f"serration{i}", t([(x + 11, 194), (x + 30.5, 194), (x + 12.5, 269), (x - 7, 269)]), 32.0, metal, bevel=0.35,
                  segments=1)
        for s in (-1, 1):
            plate(f"safety{s}", t([(262, 95, 20), (428, 92, 12), (432, 125, 14), (330, 170, 30), (290, 182, 40),
                                   (248, 138, 40)]), 2.6, metal, s * 16.2, 0.7, 3)
            plate(f"safety_pad{s}", t([(338, 108, 6), (420, 106, 6), (416, 125, 6), (345, 146, 6)]), 1.2, "steel", s * 17.3,
                  0.4)
            for x, mat in ((367, "red"), (407, "groove")):
                y, z = t.at(x, 177)
                lathe(f"safety_dot{s}{x}", [(s * 15, 0), (s * 15, 1.7), (s * 15.9, 1.6), (s * 15.9, 0)], mat, z=z, axis="x",
                      at=y, sides=18)
        y, z = t.at(292, 134)
        screw("safety_screw", y, z, 17.3, 4.0, metal)
        for s in (-1, 1):
            plate(f"rear_sight{s}", t([(279, 28, 4), (312, 30, 6), (366, 74), (330, 84), (286, 84)]), 5, small, s * 4.6, 0.5)
        plate("rear_base", t([(284, 58), (345, 58), (366, 74), (330, 84), (286, 84)]), 14, small, bevel=0.5)
    # barrel: round at the breech, then tapering to a flat top; the block at the muzzle is as wide as the slide
    a, b, c = (t.at(x, 0)[0] for x in (640, 850, 1000))
    lathe("barrel_root", [(a, 0), (a, 9.3), (b, 9.3), (b + 0.2, 8.8), (c, 8.8), (c, 0)], metal, 0, bore, 48)
    z = [t.at(0, p)[1] for p in (70, 74, 92, 120, 160, 210)]
    start = [t.at(x, 0)[0] for x in (903, 905, 908, 922, 975, 985)]
    front = t.at(1578, 0)[0]
    extrude("barrel", [(4.6, z[0], start[0], front), (6.6, z[1], start[1], front), (9.6, z[2], start[2], front),
                       (12.3, z[3], start[3], front), (13.0, z[4], start[4], front), (13.0, z[5], start[5], front - 2)], metal,
            0.9, 3)
    plate("underlug", t([(668, 161), (1404, 161), (1404, 268), (668, 268)]), 27.4, metal, bevel=0.8)
    plate("muzzle_block", t([(1412, 161), (1581, 161), (1566, 205, 6), (1531, 275, 4), (1412, 275)]), 31, metal, bevel=2.2,
          segments=4)
    tip = t.at(1581, 0)[0]
    tube("bore_ring", tip - 20, tip + 0.5, 8.4, 6.4, metal, z=bore, depth=70)
    plate("front_sight", t([(1476, 68), (1524, 34, 8), (1548, 34, 3), (1548, 82), (1490, 82)]), 3.6, small, bevel=0.5)
    plate("front_base", t([(1470, 66), (1566, 66), (1566, 80), (1470, 80)]), 7, small, bevel=0.5)
    # hammer, slide stop, bolt and pins
    plate("hammer", t([(113, 92, 6), (150, 88, 10), (200, 104), (236, 112), (200, 250), (158, 250), (166, 190, 40),
                       (122, 110, 8)]), 8, metal, bevel=1, segments=3)
    for i in range(6):
        y, _ = t.at(128 + i * 11, 0)
        z = t.at(0, 93 + i * 2)[1]
        box(f"spur{i}", y, y + 1.0, z - 1, z + 0.7, 8.2, metal, bevel=0.2)
    for s in (-1, 1):
        plate(f"stop{s}", t([(715, 288), (735, 276, 4), (806, 279, 4), (822, 312, 4), (722, 306, 6)]), 3.4, metal, s * 13.6, 0.9, 3)
        plate(f"lock{s}", t([(800, 290), (858, 292, 6), (835, 335, 10), (775, 330, 10)]), 1.6, "steel", s * 12.6, 0.5)
    for x, p, r in ((800, 338, 3.0), (613, 316, 1.7), (562, 463, 2.9)):
        y, z = t.at(x, p)
        screw(f"pin{x}", y, z, 12.6, r, metal)
    # handle
    shape = [(296, 284), (376, 281), (382, 322), (532, 325), (506, 500), (462, 815, 16), (430, 829), (162, 829),
             (128, 815, 10), (134, 735, 60), (172, 670, 60), (228, 470), (258, 462, 10), (278, 380)]
    plate("grip", t(shape), 32, handle, bevel=5.5, segments=6)
    if handle == "grip_rubber":
        inner = t([(298, 352), (512, 352), (488, 500), (448, 790, 10), (215, 790, 10), (225, 680), (268, 500)])
        for s in (-1, 1):
            pebbles(f"pebble{s}", inner, s * 16.0, s, 2.15, 0.95, 0.5, handle)
    plate("well", t([(190, 874), (522, 874), (522, 881), (190, 881)]), 21, "bore", bevel=0)
    with part("magazine"):
        plate("mag_foot", t([(216, 882, 3), (534, 878, 6), (530, 893, 6), (218, 899, 3)]), 23, metal, bevel=0.9)
        body = t([(262, 886), (448, 886), (528, 378), (342, 378)])
        plate("mag_body", body, 17, "steel", bevel=1.6)
        for i in range(6):
            y, z = t.at(370 + i * 12, 830 - i * 66)
            lathe(f"mag_hole{i}", [(8.3, 0), (8.65, 2.3)], "brass", z=z, axis="x", at=y, sides=14)
        y, z = t.at(350, 372)
        magazine_rounds(y, z, 5.6, 28)
    top, low = t.at(435, 378), t.at(355, 884)
    y, z = t.at(345, 110)
    moving((0, *top), (0, *low), (0, low[0], low[1] - 2), (0, y, z), 36)
    action((13, t.at(640, 0)[0], t.at(0, 80)[1]), 36)
    empty("muzzle", tip + 1, bore)


def scrolls(name, t, side, x, mat, lines):
    """Raised engraving: spirals and waves, traced as lines on one side."""
    for i, line in enumerate(lines):
        strap(f"{name}{i}{side}", t(line), 0.9, 0.9, mat, side * x, 0)


def spiral(cx, cy, r, turns, start=0, hand=1, steps=12):
    n = int(steps * turns)
    return [(cx + r * (1 - 0.85 * i / n) * math.cos(math.radians(start + hand * 360 * turns * i / n)),
             cy + r * (1 - 0.85 * i / n) * math.sin(math.radians(start + hand * 360 * turns * i / n))) for i in range(n + 1)]


def hand_cannon():
    """Huge engraved revolver with a slab barrel, a wooden handle and a cameo, as the game draws it."""
    t = trace(0.2375, 490, 748)
    gold, shine = "antique", "antique_bright"
    bore, drum_z = t.at(0, 480)[1], t.at(0, 534)[1]
    # frame with an open window for the cylinder
    plate("frame", t([(541, 412, 5), (600, 419), (836, 420, 6), (856, 430), (856, 452), (598, 452), (588, 470), (586, 612),
                      (797, 612), (797, 655, 16), (762, 673, 10), (590, 673, 8), (552, 660, 20), (472, 604, 40), (460, 556, 10),
                      (494, 515, 8), (497, 476, 12), (522, 470, 8)]), 25, gold, bevel=1.5, segments=3)
    # cylinder with six chambers
    r = 19.6
    y0, y1 = t.at(592, 0)[0], t.at(796, 0)[0]
    drum = lathe("cylinder", [(y0, 0), (y0, r - 1.2), (y0 + 1.2, r), (y1 - 2, r), (y1, r - 2), (y1, 0)], shine, 0, drum_z, 72,
                 0.4)
    cutters = []
    for i in range(6):
        a = math.radians(90 + 60 * i)
        x, z = 12.4 * math.cos(a), drum_z + 12.4 * math.sin(a)
        lathe(f"case{i}", [(y0 - 1.3, 0), (y0 - 1.3, 5.9), (y0 + 1, 5.9)], "brass", x, z, 24)
        lathe(f"primer{i}", [(y0 - 1.6, 0), (y0 - 1.6, 2), (y0 - 1.2, 2)], "bright", x, z, 14)
        lathe(f"mouth{i}", [(y1 + 0.1, 0), (y1 + 0.1, 5.2), (y1 - 1, 5.2)], "bore", x, z, 24)
        a += math.radians(30)
        f = (r + 2.2) * math.cos(a), drum_z + (r + 2.2) * math.sin(a)
        cutters.append(lathe(f"flute{i}", [(y0 + 16, 0), (y0 + 17, 2.4), (y0 + 20, 4.2), (y0 + 24, 4.8), (y1 + 4, 4.8), (y1 + 4, 0)],
                             shine, *f, 20))
        rod(f"notch{i}", ((r - 0.5) * math.cos(a - 0.45), y0 + 6, drum_z + (r - 0.5) * math.sin(a - 0.45)),
            ((r - 0.5) * math.cos(a - 0.45), y0 + 11, drum_z + (r - 0.5) * math.sin(a - 0.45)), 1.1, "groove", 10)
    cut(drum, cutters)
    # barrel: rounded above, a flat slab with a slanted nose below
    back = t.at(798, 0)[0]
    side = [(3.0, 429, 1547), (6.5, 431, 1549), (9.6, 437, 1552), (11.8, 448, 1556), (13.2, 463, 1560), (13.6, 480, 1562),
            (13.6, 512, 1557), (12.4, 517, 1556), (12.4, 522, 1555), (12.9, 526, 1553), (12.9, 592, 1528), (11.6, 600, 1524)]
    extrude("barrel", [(w, t.at(0, p)[1], back, t.at(x, 0)[0]) for w, p, x in side], gold, 0.5, 2, 24)
    nose = t.at(1561, 0)[0]
    tube("barrel_ring", nose - 24, nose + 0.8, 10.4, 7.6, shine, z=bore, depth=90)
    for s in (-1, 1):
        strap(f"barrel_line{s}", t([(805, 455), (1552, 455)]), 0.5, 0.7, shine, s * 12.5, 0)
    plate("front_sight", t([(1400, 434), (1480, 401, 60), (1545, 388, 4), (1552, 434)]), 7, gold, bevel=0.9, segments=3)
    plate("lug", t([(797, 592), (904, 592), (904, 602, 8), (884, 634, 16), (877, 669, 6), (797, 671)]), 17, shine, bevel=5,
          segments=5)
    lathe("ejector", [(t.at(876, 0)[0], 0), (t.at(876, 0)[0], 3.6), (t.at(890, 0)[0], 3.4), (t.at(890, 0)[0], 0)], shine, 0,
          t.at(0, 650)[1], 20)
    for s in (-1, 1):
        plate(f"rear_sight{s}", t([(541, 400, 3), (572, 402, 3), (580, 420), (541, 420)]), 4, gold, s * 3.9, 0.5)
    # hammer
    plate("hammer", t([(415, 478, 4), (450, 481, 8), (470, 496, 8), (500, 470), (545, 470), (545, 540), (500, 520), (455, 503, 8),
                       (441, 490, 6), (418, 488, 3)]), 7.5, gold, bevel=0.9, segments=3)
    for x, p, radius in ((562, 445, 3.0), (575, 655, 3.0), (685, 631, 2.8), (758, 640, 2.2)):
        y, z = t.at(x, p)
        screw(f"screw{x}", y, z, 12.5, radius, shine)
    y, z = t.at(537, 565)
    for s in (-1, 1):
        lathe(f"rosette{s}", [(s * 12, 0), (s * 12, 5.4), (s * 13.6, 5.0), (s * 13.6, 3.8), (s * 12.9, 3.4), (s * 12.9, 2.4),
                              (s * 14.2, 1.8), (s * 14.2, 0)], shine, z=z, axis="x", at=y, sides=28)
        scrolls("frame_scroll", t, s, 12.7, shine, [
            spiral(520, 615, 22, 1.4, 200), spiral(500, 575, 15, 1.2, 90, -1), spiral(552, 625, 16, 1.2, 20),
            spiral(528, 510, 16, 1.3, 120), spiral(558, 500, 13, 1.1, 300, -1), [(478, 590), (500, 625, 40), (545, 650)],
            [(515, 540), (505, 520, 20), (520, 490)], [(560, 590), (572, 560, 30), (568, 520)], spiral(566, 482, 9, 1, 60)])
        scrolls("vine", t, s, 13.1, shine, [
            spiral(1100, 560, 26, 1.7, 60), [(1112, 582), (1150, 578, 40), (1200, 582, 60), (1290, 575, 120), (1400, 540, 160),
                                             (1470, 550, 60), (1512, 582)],
            spiral(1206, 556, 17, 1.4, 110, -1), spiral(1165, 560, 13, 1.1, 220), [(1040, 556), (1060, 566, 20), (1078, 556)],
            [(1052, 574), (1070, 578, 20), (1084, 570)], [(1066, 538), (1080, 548, 10), (1086, 540)],
            [(1130, 540), (1150, 552, 20), (1180, 540)], [(1480, 556), (1494, 560, 10), (1498, 548)],
            [(1240, 578), (1256, 560, 20), (1276, 562)], [(1330, 562), (1344, 544, 20), (1362, 548)]])
    # handle
    plate("grip", t([(406, 590, 26), (424, 558, 20), (462, 560), (474, 606, 20), (552, 662, 10), (560, 680), (560, 718, 6),
                     (500, 722, 40), (452, 742, 50), (430, 800, 70), (426, 944), (202, 920), (228, 860), (300, 700, 120),
                     (378, 610, 40)]), 29, "walnut", bevel=6, segments=6)
    plate("cap", t([(196, 918, 5), (426, 942, 5), (436, 952, 4), (432, 969, 5), (198, 935, 5)]), 31, shine, bevel=1.6,
          segments=3)
    for x, p, radius in ((435, 581, 2.5), (533, 700, 2.5), (229, 899, 2.5), (392, 921, 2.5)):
        y, z = t.at(x, p)
        screw(f"grip_screw{x}", y, z, 14.4, radius, "bright")
    y, z = t.at(352, 767)
    for s in (-1, 1):
        oval(f"cameo{s}", [(s * 13, 1), (s * 15.2, 1), (s * 16.4, 0.86), (s * 17.2, 0.6), (s * 17.6, 0.3), (s * 17.7, 0)],
             "ivory", y, z, 10.6, 15.4, 12)
        oval(f"cameo_rim{s}", [(s * 13, 1.16), (s * 15.3, 1.16), (s * 16.1, 1.08), (s * 15.9, 0.98), (s * 14, 0.98)], shine, y, z,
             10.6, 15.4, 12)
        for i in range(22):  # wreath of leaves
            if 4 <= i <= 7:
                continue
            a = math.radians(360 * i / 22)
            lean = math.radians(12)
            u, v = 13.8 * math.cos(a), 18.6 * math.sin(a)
            oval(f"leaf{s}{i}", [(s * 14, 1), (s * 15.1, 0.9), (s * 15.9, 0.5), (s * 16.1, 0)], shine,
                 y + u * math.cos(lean) + v * math.sin(lean), z - u * math.sin(lean) + v * math.cos(lean), 1.3, 3.1,
                 -math.degrees(a) + (28 if i % 2 else -28), 12)
    strap("guard", t([(572, 668), (568, 744, 18), (582, 764, 14), (704, 764, 24), (752, 724, 30), (754, 690, 20), (770, 668)]),
          9, 3.2, gold, bevel=1, segments=3)
    strap("trigger", t([(652, 668), (640, 704, 30), (648, 732, 20), (670, 750)]), 6.5, 3.6, gold, bevel=1, segments=3)
    empty("muzzle", nose + 1, bore)
    action((0, y0 - 5, drum_z), 0)


def load_shell(y, z, handle, travel):
    """A full shell where it lies before it is pushed into the tube; handle: what the hand pulls to load the first one."""
    with part("magazine"):
        lathe("shell_base", [(y - 33, 0), (y - 33, 10.6), (y - 31.5, 10.6), (y - 31, 9.8), (y - 17, 9.8), (y - 17, 0)], "brass", 0, z, 28)
        lathe("shell_primer", [(y - 33.3, 0), (y - 33.3, 3), (y - 32.8, 3.2)], "bright", 0, z, 16)
        lathe("shell_hull", [(y - 17, 0), (y - 17, 9.6), (y + 30, 9.6), (y + 32, 8.6), (y + 32, 6.5), (y + 29.5, 5), (y + 29, 0)], "red", 0, z, 28)
        for i in range(8):
            a = math.radians(45 * i)
            rod(f"shell_fold{i}", (2 * math.cos(a), y + 29.2, z + 2 * math.sin(a)), (7.5 * math.cos(a), y + 31.5, z + 7.5 * math.sin(a)), 0.5,
                "groove", 6)
    moving((0, y + 75, z), (0, y - 10, z - 38), (0, y - 6, z), handle, travel)


# ---- shotguns ---------------------------------------------------------------

def pump_shotgun():
    """Pump gun whose receiver and stock are one smooth polymer shell, with a ribbed wrist and ghost-ring sight."""
    t = trace(0.56, 580, 170)
    poly, steel = "shell_polymer", "phosphate"
    bore, low = t.at(0, 70)[1], t.at(0, 122)[1]
    shell = plate("shell", t([(20, 147), (425, 106, 4), (450, 124, 10), (560, 110, 30), (600, 92, 20), (658, 46, 20), (700, 42),
                              (1020, 42, 4), (1026, 50), (1026, 101), (985, 103), (985, 152, 4), (775, 156), (625, 154, 20),
                              (560, 160, 40), (512, 205, 30), (505, 244, 5), (470, 250, 20), (418, 246, 6), (412, 234),
                              (216, 309), (206, 322, 5), (192, 320, 5), (60, 374, 4), (30, 300), (10, 190)]), 38, poly,
                  bevel=8, segments=6)
    taper(shell, [(t.at(20, 0)[0], 1.08), (t.at(420, 0)[0], 0.98), (t.at(520, 0)[0], 0.90), (t.at(640, 0)[0], 1.0),
                  (t.at(1030, 0)[0], 1.0)])
    pad = plate("butt", t([(8, 165, 12), (30, 145, 14), (52, 143), (50, 200, 90), (62, 290, 90), (88, 363), (60, 375, 8),
                           (44, 372, 8), (12, 235, 60)]), 42, "grip_rubber", bevel=7, segments=5)
    taper(pad, [(t.at(0, 0)[0], 1.02), (t.at(90, 0)[0], 1.02)])
    for s in (-1, 1):
        for i in range(16):  # short cuts in the pad
            p = 168 + i * 12
            strap(f"pad{s}{i}", t([(20 + i * 1.6, p), (48 + i * 1.6, p + 2)]), 0.7, 1.4, "groove", s * 21.3, 0)
        for i in range(22):  # ridges round the wrist
            k = i / 21
            upper = (430 + 168 * k, 138 - 26 * k)
            lower = (420 + 190 * k ** 0.8, 240 - 92 * min(1, k * 1.35) ** 0.8)
            mid = ((upper[0] + lower[0]) / 2 + 16 * (1 - k) + 4, (upper[1] + lower[1]) / 2 + 2)
            if lower[1] - upper[1] > 16:
                half = 19 * (0.98 - 0.08 * (mid[0] - 420) / 100 if mid[0] < 520 else 0.90 + 0.10 * (mid[0] - 520) / 120)
                strap(f"ridge{s}{i}", t([upper, (*mid, 60), lower]), 1.8, 2.3, poly, s * (half + 0.2), 0.6)
        strap(f"seam{s}", t([(800, 100), (1020, 101)]), 0.5, 0.8, "groove", s * 19.0, 0)
        strap(f"seam_up{s}", t([(800, 100), (800, 152)]), 0.5, 0.8, "groove", s * 19.0, 0)
    plate("port", t([(842, 53, 22), (986, 50, 22), (988, 94, 22), (844, 95, 22)]), 1.0, "bore", 18.9, 0)
    with part("bolt"):
        plate("bolt", t([(852, 62, 8), (976, 60, 8), (976, 84, 8), (852, 85, 8)]), 1.6, "steel", 18.9, 0.5)
        y, z = t.at(963, 72)
        rod("handle", (18, y, z), (27, y, z), 3.4, "steel", 20)
    for x, p in ((655, 108), (772, 126)):
        y, z = t.at(x, p)
        for s in (-1, 1):
            lathe(f"pin{x}{s}", [(s * 18.6, 0), (s * 18.6, 2.6), (s * 19.3, 2.3), (s * 19.3, 0)], "steel", z=z, axis="x", at=y,
                  sides=20)
    # barrel, magazine tube and its cap
    tip = t.at(1795, 0)[0]
    tube("barrel", t.at(1020, 0)[0], tip, 10.6, 9.2, steel, z=bore, depth=120)
    lathe("magazine", [(t.at(985, 0)[0], 0), (t.at(985, 0)[0], 12.4), (t.at(1500, 0)[0], 12.4), (t.at(1500, 0)[0], 0)], steel, 0,
          low, 40)
    a = t.at(1478, 0)[0]
    lathe("cap", [(a, 12), (a + 8, 13), (a + 9, 15.2), (a + 46, 15.2), (a + 52, 12.5), (a + 54, 8), (a + 54, 0)], poly, 0, low, 44,
          0.5)
    for i in range(20):
        g = math.radians(18 * i)
        rod(f"knurl{i}", (15.2 * math.cos(g), a + 13, low + 15.2 * math.sin(g)), (15.2 * math.cos(g), a + 42, low + 15.2 * math.sin(g)),
            0.9, poly, 8)
    plate("barrel_lug", t([(1470, 84), (1536, 84, 4), (1528, 104), (1478, 104)]), 11, steel, bevel=1.4)
    strap("sling_loop", t([(1484, 138), (1490, 158, 8), (1510, 158, 8), (1514, 138)]), 5, 3, steel, bevel=0.8)
    # pump
    with part("slide"):
        plate("pump", t([(1008, 101, 6), (1214, 101), (1218, 86, 4), (1246, 86, 4), (1252, 101), (1456, 106, 6), (1462, 126, 10),
                         (1440, 160, 14), (1300, 162), (1150, 172), (1005, 180, 16), (976, 164, 10), (984, 130)]), 45, poly,
              bevel=8, segments=6)
        for s in (-1, 1):
            strap(f"wave{s}", t([(1006, 112), (1030, 145, 40), (1075, 142, 50), (1130, 128, 80), (1300, 110, 120), (1440, 108)]), 1.6,
                  2.4, poly, s * 22.4, 0.7)
            for i in range(31):
                x = 1046 + i * 13
                upper = 148 - 36 * min(1, (x - 1046) / 190) ** 0.8
                strap(f"rib{s}{i}", t([(x + 6, upper + 6), (x, 158 if x > 1100 else 164)]), 1.6, 3.2, poly, s * 22.6, 0.6)
            box(f"bar{s}", t.at(860, 0)[0], t.at(1216, 0)[0], t.at(0, 104)[1], t.at(0, 95)[1], 3, steel, s * 13.5, 0.5)
    action((21, t.at(905, 0)[0], t.at(0, 72)[1]), 78)
    plate("gate", t([(806, 152), (962, 152), (962, 154), (806, 154)]), 21, "bore", bevel=0)
    load_shell(t.at(884, 0)[0], low, (0, t.at(1225, 0)[0], t.at(0, 172)[1]), 78)
    # guard and trigger
    outer = t([(622, 150), (794, 150), (712, 200, 24), (665, 206, 24), (642, 196, 16)])
    y, z = t.at(684, 172)
    hoop("guard", outer, arc(y, z, 20, 0, 345, 23, 11.5), 13, poly, bevel=1.5)
    strap("trigger", t([(664, 150), (652, 172, 16), (664, 196)]), 7, 3.4, "steel", bevel=1)
    # sights
    for s in (-1, 1):
        plate(f"ghost_wing{s}", t([(668, 46), (672, 20, 10), (688, 4, 8), (706, 4, 10), (722, 21, 12), (760, 24, 5), (762, 46)]), 3,
              steel, s * 8, 0.7)
    plate("ghost_base", t([(668, 46), (670, 34, 4), (760, 30, 4), (762, 46)]), 18, steel, bevel=0.8)
    y, z = t.at(697, 18)
    ring("ghost_ring", y, z, 4.6, 1.3, steel)
    strap("ghost_post", [(y, z - 4.4), (y, z - 11)], 4, 2.4, steel)
    for s in (-1, 1):
        plate(f"front_wing{s}", t([(1688, 56), (1706, 18, 10), (1738, 15, 10), (1762, 56)]), 2.4, steel, s * 6.4, 0.6)
    plate("front_base", t([(1682, 60), (1690, 50, 4), (1756, 50, 4), (1766, 60)]), 15, steel, bevel=0.8)
    y, z = t.at(1700, 30)
    rod("front_bead", (0, y, z), (0, y + 24, z), 1.5, "red", 14)
    plate("front_post", t([(1700, 50), (1706, 26), (1738, 26), (1744, 50)]), 2.2, steel, bevel=0.4)
    empty("muzzle", tip + 1, bore)


def auto_shotgun():
    """Dual-mode combat shotgun: slotted heat shield, deep ribbed fore-end, metal stock folded over the top."""
    t = trace(0.40, 145, 380)
    poly, dark, grey = "olive_polymer", "phosphate", "parkerized"
    bore, low = t.at(0, 145)[1], t.at(0, 217)[1]
    plate("receiver", t([(120, 150, 20), (300, 128), (470, 107, 30), (692, 107), (692, 250), (200, 250), (110, 240)]), 36, dark,
          bevel=5, segments=5)
    plate("housing", t([(203, 241), (692, 241), (692, 264, 6), (640, 262), (205, 265)]), 34, grey, bevel=1.4)
    plate("port", t([(454, 130, 16), (600, 124), (642, 136, 20), (642, 178), (330, 179, 6), (330, 163, 6), (470, 161)]), 0.9, "bore",
          17.9, 0)
    with part("bolt"):
        plate("bolt", t([(466, 130, 10), (604, 128, 10), (634, 142, 8), (634, 158), (470, 158, 8)]), 1.8, grey, 17.6, 0.6)
        y, z = t.at(592, 171)
        lathe("knob", [(17, 0), (17, 3), (24, 3), (26, 5), (34, 5), (35, 4), (35, 0)], "steel", z=z, axis="x", at=y, sides=24)
    action((20, t.at(560, 0)[0], t.at(0, 142)[1]), 60, slide=False)
    plate("gate", t([(508, 263), (672, 263), (672, 266), (508, 266)]), 21, "bore", bevel=0)
    load_shell(t.at(590, 0)[0], low, (20, y, z - 12), 60)
    # handle with its rear cap
    plate("grip", t([(28, 172, 16), (68, 142, 20), (112, 132, 12), (150, 196, 10), (204, 243), (208, 296, 8), (236, 334, 8),
                     (214, 342, 16), (188, 395, 60), (154, 490, 80), (149, 530, 8), (156, 550, 5), (28, 556, 30), (4, 522, 16),
                     (10, 465, 60), (62, 370, 60), (92, 330, 30), (86, 296, 30), (28, 262, 26), (22, 225, 20)]), 35, poly, bevel=6.5,
          segments=6)
    for s in (-1, 1):
        for i, (a, b, p) in enumerate(((98, 184, 352), (84, 176, 384), (68, 166, 412), (52, 158, 442), (40, 150, 471), (32, 146, 500))):
            plate(f"grip_bar{s}{i}", t([(a, p + 6, 4), (b, p, 4), (b - 3, p + 9, 4), (a - 4, p + 17, 4)]), 1.8, poly, s * 17.4, 0.6, 3)
        y, z = t.at(56, 196)
    screw("cap_screw", y, z, 17.2, 4, "steel")
    y, z = t.at(95, 133)
    strap("sling", arc(y, z, 11, -20, 200, 14), 3, 2.6, "steel", bevel=0.8)
    strap("guard", t([(222, 332), (262, 349, 30), (300, 356, 30), (335, 340, 20), (350, 314)]), 11, 3, dark, bevel=0.9)
    strap("trigger", t([(246, 262), (236, 288, 20), (246, 314, 20), (262, 332)]), 7, 4, dark, bevel=1)
    plate("safety_block", t([(334, 262), (446, 266), (436, 296, 10), (362, 322, 10), (336, 312, 8)]), 15, dark, bevel=1.4)
    for s in (-1, 1):
        plate(f"lever{s}", t([(404, 272, 6), (414, 246, 6), (490, 243, 6), (492, 270, 6)]), 5, dark, s * 18.5, 1.2, 3)
    for x, p in ((242, 232), (363, 232), (655, 230)):
        y, z = t.at(x, p)
        screw(f"pin{x}", y, z, 17.9, 2.2, "steel")
    # heat shield round the barrel
    plate("shield", t([(690, 92, 10), (938, 92, 40), (988, 106, 30), (1498, 108, 10), (1510, 122), (1512, 190), (900, 200),
                       (884, 276), (690, 277, 6)]), 45, grey, bevel=8, segments=6)
    slots = [(722, 800, 130), (818, 895, 130), (912, 990, 130), (1008, 1086, 130), (770, 846, 205), (722, 800, 230), (770, 846, 257)]
    for s in (-1, 1):
        for i, (a, b, p) in enumerate(slots):
            x = 22.6
            plate(f"slot{s}{i}", t([(a, p - 6, 5), (b, p - 6, 5), (b, p + 6, 5), (a, p + 6, 5)]), 0.6, "bore", s * x, 0)
    # fore-end
    plate("fore", t([(906, 144, 20), (1452, 142, 30), (1534, 188, 20), (1548, 204, 6), (1545, 296, 8), (1440, 300, 40),
                            (1385, 316, 60), (1280, 316, 60), (1215, 298, 60), (1130, 290), (916, 292, 10), (908, 311, 8),
                            (880, 306, 8), (882, 190, 14), (900, 184, 10)]), 57, poly, bevel=10, segments=7)
    for s in (-1, 1):
        for i in range(13):
            x = 938 + i * 31
            low_end = 284 if x < 1180 else 250
            plate(f"fore_rib{s}{i}", t([(x, 160, 8), (x + 21, 160, 8), (x + 21, low_end, 8), (x, low_end, 8)]), 2.4, poly, s * 28.2, 0.9,
                  3)
        y, z = t.at(1488, 270)
        lathe(f"fore_screw{s}", [(s * 28, 0), (s * 28, 4.6), (s * 29.2, 4.2), (s * 29.2, 2.6), (s * 28.4, 2.4), (s * 28.4, 0)], "groove",
              z=z, axis="x", at=y, sides=24)
    # barrel, choke, magazine tube
    tip = t.at(1995, 0)[0]
    tube("barrel", t.at(1495, 0)[0], t.at(1900, 0)[0], 10.4, 9.2, grey, z=bore, depth=10)
    a = t.at(1888, 0)[0]
    tube("choke", a, tip, 12.4, 9.2, grey, z=bore, depth=110)
    for i in range(4):
        lathe(f"choke_ring{i}", [(a + 6 + i * 4, 12.3), (a + 6 + i * 4, 13), (a + 8 + i * 4, 13), (a + 8 + i * 4, 12.3)], grey, 0, bore, 40)
    a, b = t.at(1540, 0)[0], t.at(1982, 0)[0]
    lathe("tube", [(a, 0), (a, 11.6), (b - 1.5, 11.6), (b, 10), (b, 0)], grey, 0, low, 44)
    for i in range(5):
        y = a + 4 + i * 6.4
        lathe(f"collar{i}", [(y, 11.5), (y + 1, 14.6), (y + 4.4, 14.6), (y + 5.4, 11.5)], grey, 0, low, 44)
    y = t.at(1620, 0)[0]
    lathe("flange", [(y, 11.5), (y, 17), (y + 1, 18), (y + 3, 18), (y + 4, 17), (y + 4, 11.5)], grey, 0, low, 44)
    plate("front_sight", t([(1778, 128), (1784, 118), (1832, 112, 8), (1838, 68, 4), (1864, 68, 4), (1880, 112), (1890, 128)]), 6, grey,
          bevel=0.9)
    plate("shield_lug", t([(1462, 110), (1466, 99, 3), (1488, 99, 3), (1492, 110)]), 8, dark, bevel=0.6)
    # stock folded forward: two pressed side plates and a web, with holes right through
    arm = t([(112, 150, 20), (160, 125, 10), (440, 29, 40), (500, 5, 40), (816, 5, 4), (816, 88, 4), (530, 90, 60), (440, 112, 60),
             (160, 194, 20), (118, 190, 20)])
    for s in (-1, 1):
        side = plate(f"arm{s}", arm, 3, grey, s * 20.5, 0.7)
        holes = []
        for x in (540, 606, 672, 738):
            y, z = t.at(x, 44)
            holes.append(lathe(f"hole{s}{x}", [(s * 14, 0), (s * 14, 9.8), (s * 28, 9.8), (s * 28, 0)], grey, z=z, axis="x", at=y, sides=32))
            lathe(f"hole_rim{s}{x}", [(s * 21.8, 9.8), (s * 22.5, 10.2), (s * 22.5, 11.2), (s * 21.8, 11.8)], grey, z=z, axis="x", at=y,
                  sides=32)
        cut(side, holes)
        strap(f"press{s}", t([(178, 152, 14), (440, 52, 20), (474, 42, 14), (478, 66, 14), (440, 84, 20), (184, 174, 14), (168, 164, 8)]),
              1.0, 1.6, grey, s * 22.1, 0.4, closed=True)
        y, z = t.at(138, 160)
        lathe(f"pivot{s}", [(s * 17, 0), (s * 17, 9), (s * 23.4, 9), (s * 24, 8.2), (s * 24, 5), (s * 23.2, 4.6), (s * 23.2, 0)], dark, z=z,
              axis="x", at=y, sides=36)
    plate("web", t([(440, 31, 40), (500, 7, 40), (816, 7), (816, 14), (502, 14, 40), (444, 38, 40)]), 40, grey, bevel=0.5)
    plate("hook", t([(832, 5, 4), (1072, 13, 4), (1064, 80, 20), (1050, 92, 10), (1000, 86), (836, 78, 6)]), 46, grey, bevel=3,
                 segments=4)
    for x, p in ((853, 17), (853, 52), (889, 55)):
        y, z = t.at(x, p)
        screw(f"hook_screw{x}{p}", y, z, 23, 3, "steel")
    empty("muzzle", tip + 1, bore)


# ---- automatic weapons --------------------------------------------------------

def machine_pistol():
    """Compact polymer sub machine gun: clip in the handle, folded stock on the right, fore grip, lugged steel muzzle."""
    t = trace(0.22, 520, 690, 6)
    poly = "shell_polymer"
    bore = t.at(1300, 401)[1]
    plate("upper", t([(128, 150, 12), (136, 96, 6), (380, 122), (1050, 206), (1130, 212), (1182, 242, 16), (1194, 300, 10),
                      (1200, 514, 10), (1076, 516), (1060, 420), (126, 300)]), 37, poly, bevel=3.4, segments=4)
    plate("lower", t([(64, 318), (70, 360, 30), (376, 428, 40), (414, 462, 20), (412, 540), (396, 600), (352, 872, 6),
                              (440, 888), (600, 906, 8), (604, 770), (648, 590, 20), (632, 530, 20), (664, 462, 20), (700, 448, 10),
                              (790, 462, 20), (846, 516, 30), (900, 524), (1190, 516), (1190, 380), (740, 340)]), 33, poly, bevel=5,
                  segments=5)
    strap("guard", t([(634, 520), (652, 570, 30), (710, 592, 30), (780, 602, 30), (822, 588, 20), (868, 530), (884, 512)]), 15, 3.4,
          poly, bevel=1, segments=3)
    strap("trigger", t([(722, 440), (708, 495, 30), (720, 540, 20), (752, 563)]), 7, 3.8, poly, bevel=1)
    for s in (-1, 1):
        for i in range(13):  # ribs of the handle, front and back
            k = i / 12
            a = (524 - 26 * k, 622 + 232 * k)
            plate(f"front_rib{s}{i}", t([a, (a[0] + 104 - 2 * k, a[1] + 10), (a[0] + 103, a[1] + 20), (a[0] - 1, a[1] + 10)]), 2.6, poly,
                  s * 15.9, 0.5)
            b = (402 - 40 * k, 592 + 236 * k)
            plate(f"back_rib{s}{i}", t([b, (b[0] + 36 + 24 * k, b[1] + 6), (b[0] + 35 + 24 * k, b[1] + 15), (b[0] - 2, b[1] + 9)]), 2.6,
                  poly, s * 15.9, 0.5)
        plate(f"catch{s}", t([(514, 544, 5), (556, 548), (574, 522, 8), (594, 522, 8), (580, 578, 8), (514, 568, 5)]), 2.4, poly,
              s * 17.0, 0.7)
        plate(f"selector{s}", t([(548, 418, 5), (604, 424, 5), (604, 458, 5), (548, 450, 5)]), 6, "steel", s * 17.5, 1)
        for i in range(10):  # slashes on the nose
            x, p = 1078 - 50 * i if i < 5 else 878, 286 + 13 * min(i, 4) + (0 if i < 5 else 17 * (i - 4))
            if p < 330:
                strap(f"slash{s}{i}", t([(x, p), (1168, p + (1168 - x) * 0.13)]), 0.5, 1.0, "groove", s * 18.5, 0)
        for i in range(7):
            p = 408 + i * 15
            strap(f"slash_low{s}{i}", t([(1086, p), (1186, p + 10)]), 0.5, 1.0, "groove", s * 18.5, 0)
        strap(f"side_line{s}", t([(345, 138), (1020, 224)]), 0.5, 1.6, "groove", s * 18.1, 0)
    # port with the bolt
    plate("port_rim", t([(408, 186, 24), (600, 206, 24), (590, 308, 20), (398, 284, 20)]), 1.4, poly, 18.4, 0.6)
    plate("port", t([(418, 196, 20), (590, 216, 20), (580, 298, 14), (410, 276, 14)]), 0.8, "bore", 19.0, 0)
    with part("bolt"):
        plate("bolt", t([(426, 204, 14), (584, 222, 14), (574, 290, 8), (420, 270, 8)]), 1.5, "steel", 18.9, 0.5)
        y, z = t.at(566, 254)
        lathe("bolt_hole", [(19.75, 0), (19.8, 4.4)], "bore", z=z, axis="x", at=y, sides=24)
    action((21, t.at(510, 245)[0], t.at(510, 245)[1]), 32)
    # rail, sights, charging handle
    plate("rail", t([(350, 126), (384, 110), (1052, 196), (1052, 214), (350, 140)]), 17, poly, bevel=0.6)
    for i in range(12):
        x = 392 + i * 55
        p = 110 + (x - 384) * 0.1287
        plate(f"tooth{i}", t([(x, p - 2), (x + 8, p - 12), (x + 30, p - 9), (x + 34, p + 6), (x, p + 4)]), 21, poly, bevel=0.5)
    for s in (-1, 1):
        plate(f"rear_sight{s}", t([(276, 106), (290, 54, 5), (350, 54, 8), (382, 110), (360, 122), (280, 114)]), 5, poly, s * 5.4, 0.7)
        plate(f"front_sight{s}", t([(1050, 212), (1092, 204), (1112, 190, 5), (1130, 192, 5), (1172, 232)]), 3, poly, s * 7, 0.6)
    plate("rear_bar", t([(276, 106), (284, 78), (366, 84), (382, 110), (360, 122), (280, 114)]), 15, poly, bevel=0.6)
    plate("front_post", t([(1112, 214), (1116, 194), (1126, 195), (1132, 218)]), 2, "steel", bevel=0.3)
    y, z = t.at(312, 108)
    screw("sight_screw", y, z, 7.9, 2.2, "steel")
    with part("slide"):
        plate("handle", t([(138, 80, 6), (224, 90, 6), (224, 148, 4), (136, 140, 6)]), 30, poly, bevel=1.4, segments=3)
        for i in range(4):
            plate(f"handle_rib{i}", t([(146 + i * 18, 86), (154 + i * 18, 87), (154 + i * 18, 143), (146 + i * 18, 142)]), 31.4, poly,
                  bevel=0.5)
        plate("handle_bar", t([(215, 104), (272, 110), (272, 128), (215, 122)]), 9, "steel", bevel=0.6)
    # stock folded along the right side: rail, hinge and the butt beside the fore grip
    plate("stock_rail", t([(20, 256, 8), (78, 250, 6), (764, 356), (746, 416), (20, 314, 8)]), 9, poly, 20.5, 1.6, 3)
    plate("stock_line", t([(74, 222, 5), (126, 216), (770, 338), (764, 354), (74, 248)]), 5, poly, 19, 0.8)
    plate("stock_hinge", t([(754, 372, 6), (776, 358, 8), (1050, 386, 12), (1072, 400, 10), (1072, 545), (1000, 545, 10), (950, 512, 20),
                            (890, 490, 30), (800, 440, 20), (750, 416)]), 11, poly, 21, 2.2, 4)
    plate("stock_butt", t([(934, 604, 20), (966, 560, 20), (956, 524), (1000, 545), (1072, 530), (1072, 940, 10), (1040, 958, 12),
                           (978, 954, 8)]), 11, poly, 21, 2.2, 4)
    strap("butt_line", t([(976, 560), (984, 940)]), 0.6, 1.4, "groove", 26.5, 0)
    for i in range(9):
        plate(f"butt_tooth{i}", t([(1028, 440 + i * 53, 8), (1074, 440 + i * 53), (1074, 468 + i * 53), (1040, 468 + i * 53, 10)]), 3, poly,
              25.5, 0.7)
    # fore grip
    plate("fore_grip", t([(960, 505), (1196, 505), (1190, 520, 8), (1120, 522, 20), (1104, 560, 20), (1132, 690, 20), (1146, 850),
                          (1156, 990, 10), (984, 998, 10), (972, 850)]), 29, poly, bevel=6, segments=6)
    for i in range(10):
        p = 690 + i * 17
        x = 1128 + i * 1.8
        plate(f"fore_rib{i}", t([(x - 56, p - 4), (x + 4, p + 2), (x + 5, p + 10), (x - 55, p + 4)]), 28.6, poly, bevel=0.5)
    plate("hook", t([(1192, 470), (1266, 478, 14), (1252, 510, 10), (1271, 604, 6), (1240, 613, 6), (1220, 540, 20), (1196, 514)]), 9, poly,
          bevel=1.4, segments=3)
    # muzzle with its lugs
    a, tip = t.at(1180, 400)[0], t.at(1385, 410)[0]
    k = (tip - a) / 100
    lathe("muzzle_steel", [(a, 0), (a, 12), (a + 12 * k, 12), (a + 14 * k, 14.6), (a + 24 * k, 14.6), (a + 26 * k, 13), (a + 46 * k, 13),
                           (a + 49 * k, 14.8), (a + 57 * k, 14.8), (a + 60 * k, 12.8), (a + 97 * k, 12.8), (tip, 12), (tip, 10.2)],
          "bright", 0, bore, 52)
    lathe("muzzle_cup", [(tip, 10.2), (tip - 26, 10.2), (tip - 26, 4.6)], "steel", 0, bore, 44)
    lathe("muzzle_bore", [(tip - 26, 4.6), (tip - 70, 4.6), (tip - 70, 0)], "bore", 0, bore, 32)
    lathe("nose_ring", [(a - 4, 17), (a + 2, 17), (a + 4, 15), (a + 4, 11)], poly, 0, bore, 44)
    # clip
    plate("well", t([(392, 884), (580, 903), (580, 909), (392, 890)]), 24, "bore", bevel=0)
    with part("magazine"):
        plate("mag_body", t([(430, 424), (606, 444), (578, 912), (552, 1284, 14), (490, 1300, 14), (362, 1266, 6), (390, 890)]), 21, "smoke",
              bevel=2, segments=3)
        for s in (-1, 1):
            strap(f"mag_rail{s}", t([(458, 915), (434, 1236)]), 0.8, 1.1, "smoke", s * 10.6, 0.3)
            strap(f"mag_rail_b{s}", t([(488, 915), (466, 1240)]), 0.8, 1.1, "smoke", s * 10.6, 0.3)
            for i in range(3):
                strap(f"mag_step{s}{i}", t([(448 - 8 * i, 994 + 97 * i), (486 - 8 * i, 1000 + 97 * i)]), 1.4, 1.8, "smoke", s * 10.6, 0.5)
                y, z = t.at(463 - 7 * i, 950 + 97 * i)
                lathe(f"mag_hole{s}{i}", [(s * 10.55, 0), (s * 10.75, 2.1)], "brass", z=z, axis="x", at=y, sides=14)
        y, z = t.at(440, 430)
        magazine_rounds(y, z, 5, 27)
    top, out, hold = t.at(520, 430), t.at(486, 898), t.at(466, 1130)
    y, z = t.at(180, 114)
    moving((0, *top), (0, *out), (0, *hold), (0, y, z), 32)
    empty("muzzle", tip + 1, bore)


def assault_rifle():
    plate("lower", [(-38, 34), (-44, 48), (-40, 62), (162, 62), (162, 44), (154, 22), (92, 22), (84, 34)], 30, "dark",
          bevel=2.2)
    plate("upper", [(-42, 60), (-42, 84), (-34, 92), (170, 92), (176, 86), (176, 60)], 34, "dark", bevel=2.8, segments=3)
    plate("port", [(62, 66), (124, 66), (124, 82), (62, 82)], 1.0, "bore", 16.8, 0)
    with part("bolt"):
        plate("bolt", [(66, 68), (112, 68), (112, 80), (66, 80)], 1.8, "bright", 16.5, 0.6)
    action((19, 94, 74), 45, slide=False)
    plate("deflector", [(44, 66), (60, 66), (60, 84)], 9, "dark", 18, 1.6)
    rod("assist", (15, 34, 74), (25, 28, 74), 6, "steel")
    box("rail", -38, 392, 92, 96, 16, "dark", bevel=0.5)
    ribs("tooth", -34, 384, 42, 96, 99.5, 20, "dark", 5)
    # handguard, eight-sided, with slots
    lathe("handguard", [(174, 0), (174, 25), (178, 27), (386, 27), (392, 24), (392, 0)], "olive", 0, 69, 8, 1.6)
    for i in range(8):
        y = 192 + i * 24
        for s in (-1, 1):
            plate(f"slot{i}{s}", [(y, 65), (y + 15, 65), (y + 15, 73), (y, 73)], 0.8, "bore", s * 25.0, 0)
    tube("barrel", 388, 520, 8.6, 3.6, "blued", z=72, depth=60)
    lathe("gas_block", [(420, 9), (420, 14), (446, 14), (446, 9)], "steel", 0, 74, 24, 1)
    plate("front_sight", [(420, 84), (446, 84), (438, 112), (430, 112)], 5, "steel", bevel=0.8)
    lathe("flash_hider", [(512, 9), (514, 12), (560, 12), (564, 10), (564, 4.4)], "steel", 0, 72, 30)
    lathe("hider_bore", [(564, 4.4), (520, 4.4), (520, 0)], "bore", 0, 72, 20)
    for i in range(5):
        a = math.radians(18 + 72 * i)
        rod(f"prong{i}", (11.2 * math.cos(a), 530, 72 + 11.2 * math.sin(a)), (11.2 * math.cos(a), 558, 72 + 11.2 * math.sin(a)),
            1.9, "bore", 10)
    # optic: tube sight on a riser
    box("mount", 26, 78, 98, 108, 20, "dark", bevel=1.2)
    lathe("optic", [(14, 13), (14, 18.5), (20, 20), (82, 20), (90, 18.5), (90, 13)], "polymer", 0, 126, 40, 0.8)
    lathe("lens_front", [(84, 0), (86, 13.4)], "red", 0, 126, 32)
    lathe("lens_back", [(18, 13.4), (17, 0)], "bore", 0, 126, 32)
    lathe("turret", [(144, 9), (152, 9), (153, 7.6), (153, 0)], "steel", 0, 0, 24, axis="z", at=50)
    # curved magazine
    with part("magazine"):
        front = arc(-90, 20, 236, 0, -38, 12)
        back = arc(-90, 20, 178, -40, 0, 12)
        plate("magazine", front + back, 23, "blued", bevel=1.8)
        for k, off in enumerate((14, 28, 42)):
            strap(f"mag_rib{k}", arc(-90, 20, 178 + off, -4, -35, 12), 24.4, 3, "steel", bevel=0.4)
        box("mag_top", 93, 141, 14, 50, 20, "blued", bevel=1.2)
        magazine_rounds(95, 52, 5, 44)
    box("well", 90, 146, 21.4, 26, 25, "bore", bevel=0)
    with part("slide"):
        plate("charge", [(-54, 85), (-46, 82), (-24, 82), (-24, 90), (-54, 90)], 42, "steel", bevel=1.4)
        ribs("charge_grip", -52, -46, 3, 84, 90.8, 42.6, "dark", 1.2)
        box("charge_bar", -30, 60, 84, 89, 9, "steel", bevel=0.6)
    moving((0, 117, 50), (0, 117, 20), (0, 96, -70), (0, -46, 87), 62)
    grip([(-34, 38), (8, 36), (4, 10), (-6, -24), (-16, -58), (-22, -64), (-56, -58), (-54, -46), (-44, -14), (-38, 14)], 29,
         "rubber", (-32, 16, -6, -46, -16))
    # stock on a buffer tube
    lathe("buffer", [(-42, 0), (-42, 15), (-230, 15), (-230, 0)], "blued", 0, 72, 32)
    plate("stock", [(-120, 92), (-120, 56), (-150, 50), (-236, -24), (-256, -24), (-260, 92)], 34, "olive", bevel=4,
          segments=3)
    plate("stock_gap", [(-172, 48), (-230, 0), (-230, 48)], 34.6, "bore", bevel=0)
    plate("butt", [(-256, -28), (-270, -28), (-274, 94), (-258, 94)], 34, "rubber", bevel=3, segments=3)
    guard(4, 86, 34, 30, "dark", 12)
    trigger(30, 34, "steel", 7)
    for s in (-1, 1):
        plate(f"selector{s}", [(-14, 46), (2, 48), (2, 52), (-12, 54)], 3, "steel", s * 16, 0.8)
    screw("pin", 8, 54, 15, 2.6)
    screw("pin2", 150, 50, 15, 2.6)
    empty("muzzle", 565, 72)


def minigun():
    """Six barrels, held by a rear spade grip and a top handle."""
    axis = 40
    for i in range(6):
        a = math.radians(30 + 60 * i)
        x, z = 24 * math.cos(a), axis + 24 * math.sin(a)
        tube(f"barrel{i}", 250, 720, 8.4, 4.4, "blued", x, z, 70, 24)
        lathe(f"collar{i}", [(250, 8), (250, 10.6), (270, 10.6), (272, 8)], "steel", x, z, 24)
    for k, y in enumerate((330, 470, 610, 696)):
        lathe(f"clamp{k}", [(y, 0), (y, 34), (y + 2, 36), (y + 12, 36), (y + 14, 34), (y + 14, 0)], "steel", 0, axis, 48)
    rod("spindle", (0, 250, axis), (0, 716, axis), 8, "dark", 24)
    # receiver and motor
    lathe("housing", [(60, 0), (60, 44), (66, 50), (196, 50), (206, 44), (250, 40), (254, 36), (254, 0)], "dark", 0, axis, 56,
          1.4)
    for i in range(5):
        lathe(f"fin{i}", [(208 + i * 8, 40), (208 + i * 8, 46), (212 + i * 8, 46), (212 + i * 8, 40)], "steel", 0, axis, 56)
    for i in range(8):
        a = math.radians(45 * i + 22.5)
        x, z = 38 * math.cos(a), axis + 38 * math.sin(a)
        lathe(f"bolt{i}", [(58, 0), (58, 3.6), (61, 3.6)], "bright", x, z, 6)
    lathe("motor", [(70, 0), (70, 22), (74, 24), (168, 24), (172, 22), (172, 0)], "steel", 48, 78, 36, 1)
    ribs("motor_fin", 84, 156, 9, 62, 94, 50, "dark", 2.4, 0, 48)
    box("feed", 90, 170, -34, 0, 58, "dark", bevel=3)
    # belt of rounds into the feed
    for i in range(9):
        t = i / 8
        x, z = -40 - 44 * math.sin(t * 1.9), -14 - 104 * t
        lathe(f"belt{i}", [(96, 0), (96, 6), (142, 6), (146, 4), (162, 1.4), (163, 0)], "brass", x, z, 16)
        lathe(f"link{i}", [(106, 6.2), (106, 7.4), (118, 7.4), (118, 6.2)], "steel", x, z, 16)
    # rear plate, grips, carry handle
    lathe("rear", [(38, 0), (38, 40), (42, 46), (60, 46), (60, 0)], "steel", 0, axis, 56)
    grip([(-20, 26), (16, 26), (14, 0), (10, -40), (4, -62), (-28, -62), (-26, -30), (-22, 0)], 32, "rubber",
         (-16, 12, 8, -48, -4))
    plate("neck", [(-24, 24), (-28, 46), (44, 60), (44, 22)], 26, "dark", bevel=3)
    guard(12, 62, 26, 34, "dark", 13)
    trigger(26, 26, "red", 9)
    for y in (96, 236):
        box(f"post{y}", y, y + 12, axis + 40, 130, 14, "steel", bevel=2)
    lathe("carry", [(84, 0), (84, 12), (90, 15), (254, 15), (260, 12), (260, 0)], "rubber", 0, 136, 32, 1.4)
    empty("muzzle", 721, axis)
    action((40, 130, -30), 0)


def crossbow():
    """Compact recurve crossbow with a loaded bolt."""
    plate("rail", [(-60, 44), (-60, 66), (330, 66), (338, 60), (338, 48), (300, 40), (120, 40), (90, 32), (-20, 30)], 30,
          "polymer", bevel=3, segments=3)
    for s in (-1, 1):
        box(f"track{s}", 40, 334, 66, 70, 6, "steel", s * 8, 0.6)
    # limbs sweep back from the riser; built flat, one plate per section
    plate("riser", [(296, 34), (344, 34), (352, 44), (352, 70), (344, 78), (296, 78)], 74, "dark", bevel=4, segments=3)
    tips = []
    for s in (-1, 1):
        pts = [(36, 330, 57), (90, 340, 57), (150, 326, 57), (200, 290, 57), (236, 246, 57), (252, 206, 57), (262, 214, 57)]
        for i, (p, q) in enumerate(zip(pts, pts[1:])):
            r = 9.5 - i * 0.9
            rod(f"limb{s}{i}", (s * p[0], p[1], p[2]), (s * q[0], q[1], q[2]), r, "olive", 14)
            lathe(f"joint{s}{i}", [(-r * 1.02, 0), (-r * 0.7, r * 0.72), (0, r * 1.02), (r * 0.7, r * 0.72), (r * 1.02, 0)],
                  "olive", s * q[0], q[2], 14, at=0).location.y = q[1] * 0.001
        tips.append((s * 252, 206, 57))
        for k in (66, 120):
            y = 336 if k == 66 else 334
            rod(f"wrap{s}{k}", (s * k, y, 57), (s * (k + 12), y + 1, 57), 11, "rubber", 18)
    # drawn string, serving, latch
    nock = (0, 62, 74)
    for t in tips:
        rod(f"string{t[0]}", t, nock, 1.5, "string", 8)
    rod("serving", (-16, 70, 73.4), (16, 70, 73.4), 2.4, "red", 10)
    plate("latch", [(36, 66), (66, 66), (60, 82), (40, 86)], 22, "steel", bevel=2)
    # bolt
    rod("shaft", (0, 64, 75), (0, 372, 75), 3.4, "dark", 16)
    lathe("head", [(370, 3.4), (372, 6.6), (380, 6.6), (410, 0)], "bright", 0, 75, 4)
    for i in range(3):
        a = math.radians(90 + 120 * i)
        c, s = math.cos(a), math.sin(a)
        rod(f"vane{i}", (c * 5, 74, 75 + s * 5), (c * 8.4, 112, 75 + s * 8.4 if i else 83.4), 1.3, "red", 6)
        rod(f"vane_b{i}", (c * 8.4, 84, 75 + s * 8.4), (c * 4, 122, 75 + s * 4), 1.3, "red", 6)
    # stirrup, grip, stock, sight
    strap("stirrup", [(348, 40), (392, 34), (410, 56), (392, 78), (348, 72)], 10, 6, "steel", bevel=1.4)
    grip([(-24, 36), (18, 34), (13, 10), (6, -20), (-2, -56), (-8, -64), (-44, -62), (-46, -52), (-36, -18), (-32, 8)], 31,
         "rubber", (-26, 14, 2, -46, -10))
    plate("stock", [(-56, 66), (-56, 40), (-110, 34), (-236, -22), (-258, -22), (-262, 70)], 30, "polymer", bevel=4,
          segments=3)
    plate("stock_gap", [(-150, 44), (-230, 6), (-230, 50), (-150, 52)], 30.6, "bore", bevel=0)
    plate("butt", [(-258, -26), (-272, -26), (-276, 74), (-260, 74)], 32, "rubber", bevel=3, segments=3)
    guard(12, 72, 35, 33, "polymer", 13)
    trigger(32, 34, "steel", 8)
    for y in (-22, 22):
        box(f"ring_post{y}", y, y + 12, 64, 96, 12, "dark", bevel=1.4)
    lathe("scope", [(-62, 14), (-62, 19), (-34, 19), (-26, 13), (52, 13), (66, 21), (98, 21), (98, 16)], "dark", 0, 112, 40, 0.8)
    lathe("scope_front", [(92, 0), (94, 17)], "red", 0, 112, 32)
    lathe("scope_back", [(-58, 15), (-59, 0)], "bore", 0, 112, 32)
    lathe("scope_knob", [(124, 8), (134, 8), (135, 6.8), (135, 0)], "steel", 0, 0, 24, axis="z", at=10)
    empty("muzzle", 412, 75)


# ---- the hand that is not on the gun --------------------------------------------

def glove(side):
    """Closed leather glove; side 1 right, -1 left. Here y runs from the little finger to the thumb,
    -z is where the knuckles point, and the back of the hand is towards x * side."""
    def link(name, a, b, r, mat="rubber"):
        a, b = [(side * p[0], p[1], p[2]) for p in (a, b)]
        rod(name, a, b, r, mat, 18)
        for i, p in enumerate((a, b)):
            lathe(f"{name}_{i}", [(p[1] + r * math.sin(math.radians(t)), r * math.cos(math.radians(t)) if abs(t) < 90 else 0)
                                  for t in range(-90, 91, 18)], mat, p[0], p[2], 18)

    for i, y in enumerate((-31, -10, 11, 32)):
        r = 8.6 if i == 0 else 9.8
        reach = (-4, 0, 1, -1)[i]
        link(f"near{i}", (24, y, -6), (12, y, -34 - reach), r)
        link(f"middle{i}", (12, y, -34 - reach), (-15, y, -31 - reach), r)
        link(f"tip{i}", (-15, y, -31 - reach), (-19, y, -10), r * 0.94)
        link(f"back{i}", (27, y * 0.96, 0), (27, y * 0.72, 48), 11.5)
        lathe(f"stud{i}", [(side * 35, 0), (side * 35, 4), (side * 38, 3), (side * 38, 0)], "steel", z=-3, axis="x", at=y)
    link("palm", (18, -18, 20), (18, 18, 20), 15)
    link("thumb0", (18, 22, 40), (2, 44, 18), 12)
    link("thumb1", (2, 44, 18), (-18, 46, -6), 10.5)
    link("thumb2", (-18, 46, -6), (-22, 42, -26), 9)
    link("wrist", (25, 0, 48), (25, -2, 78), 25)
    rod("cuff", (side * 25, -2, 76), (side * 25, -4, 128), 33, "dark", 32)
    rod("cuff_line", (side * 25, -2, 74), (side * 25, -2.2, 80), 34.4, "steel", 32)
    rod("arm", (side * 25, -4, 127), (side * 25, -4, 129), 30, "bore", 32)


def glove_left():
    glove(-1)


def glove_right():
    glove(1)


# ---- what a shot leaves behind, and where it goes --------------------------------

def casings():
    """Empty cases, lying along y around the origin: pistol (body), rifle (magazine), shotgun (slide)."""
    def case(name, y, r, length, neck, neck_at, mat):
        lathe(name, [(y, 0), (y, r * 1.04), (y + 1.2, r * 1.04), (y + 1.8, r * 0.86), (y + 3, r * 0.86), (y + 3.8, r),
                     (y + neck_at, r), (y + min(neck_at + 6, length), neck), (y + length, neck),
                     (y + length, neck * 0.88), (y + 5, neck * 0.88), (y + 5, 0)], mat, 0, 0, 24)
        lathe(name + "_primer", [(y - 0.15, 0), (y - 0.15, r * 0.4), (y + 0.3, r * 0.42)], "bright", 0, 0, 14)

    case("pistol", -16, 6.9, 32, 6.9, 32, "brass")
    with part("magazine"):
        case("rifle", -22, 4.9, 45, 3.3, 34, "brass")
    with part("slide"):
        case("base", -32, 10.2, 16, 10.2, 16, "brass")
        lathe("hull", [(-17, 0), (-17, 9.9), (32, 9.9), (34, 9.2), (34, 8.4), (-12, 8.4), (-12, 0)], "red", 0, 0, 24)


def flash():
    """Muzzle flashes, burning forward from the origin: four shapes, one per part."""
    for v, name in enumerate(("body", "magazine", "slide", "bolt")):
        rng = random.Random(40 + v)
        with part(name):
            flame("core", (0, -4, 0), (0, 1, 0), 95, 15, "flame_core", v + 1, 0.2)
            flame("mid", (0, -6, 0), (rng.uniform(-0.08, 0.08), 1, rng.uniform(-0.08, 0.08)), 165, 29, "flame_mid", v + 5)
            flame("outer", (0, -8, 0), (rng.uniform(-0.1, 0.1), 1, rng.uniform(-0.1, 0.1)), 235, 44, "flame_outer", v + 9, 0.6)
            arms = (5, 4, 6, 3)[v]
            for i in range(arms):
                a = 2 * math.pi * (i + rng.uniform(-0.22, 0.22)) / arms
                lean = rng.uniform(0.35, 0.8)
                d = (math.cos(a), lean, math.sin(a))
                n = rng.uniform(70, 125)
                flame(f"arm{i}", (0, 2, 0), d, n, n * 0.17, "flame_outer", v * 10 + i + 20, 0.6)
                flame(f"arm_core{i}", (0, 2, 0), d, n * 0.68, n * 0.09, "flame_mid", v * 10 + i + 50, 0.3)
            lathe("glow", [(40 - 165 * math.cos(math.radians(t)), 165 * math.sin(math.radians(t)) if 0 < t < 180 else 0)
                           for t in range(0, 181, 10)], "flame_glow", 0, 0, 36)


def pointer():
    """Crosshair (body), facing back along y, one metre in radius; laser beam (slide), a metre long and thick."""
    def flat(name, r0, r1):
        lathe(name, [(0, r0), (0, r1), (10, r1), (10, r0), (0, r0)] if r0 else [(0, 0), (0, r1), (10, r1), (10, 0)],
              "reticle", 0, 0, 48)
    flat("ring", 860, 1000)
    flat("dot", 0, 130)
    for i in range(4):
        a = math.pi / 2 * i
        c, s = round(math.cos(a)), round(math.sin(a))
        rod(f"tick{i}", (c * 640, 5, s * 640), (c * 1300, 5, s * 1300), 50, "reticle", 8)
    with part("magazine"):   # the dot a laser leaves
        flat("spot", 0, 1000)
    with part("slide"):
        lathe("beam", [(0, 0), (0, 1000), (1000, 1700), (1000, 0)], "laser", 0, 0, 16)


ALL = {
    "magnum": magnum,
    "gold_magnum": gold_magnum,
    "hand_cannon": hand_cannon,
    "pump_shotgun": pump_shotgun,
    "auto_shotgun": auto_shotgun,
    "machine_pistol": machine_pistol,
    "assault_rifle": assault_rifle,
    "minigun": minigun,
    "crossbow": crossbow,
    "glove_left": glove_left,
    "glove_right": glove_right,
    "casings": casings,
    "flash": flash,
    "pointer": pointer,
}

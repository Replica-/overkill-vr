"""Original weapon models for overkill-vr, one function each. See kit.py for the axes."""
import math
import random

from kit import (action, arc, box, cut, empty, flame, grip, guard, lathe, moving, part, plate, ribs, rod, screw, strap, trigger, tube)


def magazine_rounds(y, z, radius, length):
    """The two uppermost rounds, lying in the lips of a magazine."""
    for i in range(2):
        lathe(f"loaded{i}", [(y, 0), (y, radius), (y + length * 0.72, radius), (y + length * 0.86, radius * 0.72),
                             (y + length, 0)], "brass", (-1) ** i * radius * 0.45, z - i * radius * 1.7, 18)


# ---- pistols ----------------------------------------------------------------

def heavy_pistol(body, small, handle, trim):
    """Big-bore automatic with a ribbed, flat-topped barrel."""
    # frame and dust cover
    plate("frame", [(-34, 32), (-38, 46), (-30, 52), (128, 52), (128, 40), (120, 33), (52, 33), (46, 27), (22, 27),
                    (14, 30), (8, 24), (-18, 24)], 25, body, bevel=1.6)
    # slide: rear block with an angled front
    with part("slide"):
        plate("slide", [(-44, 53), (-46, 72), (-40, 84), (62, 84), (76, 66), (78, 53)], 29, body, bevel=2.2, segments=3)
        ribs("serration", -36, -8, 8, 56, 79, 30.4, body, 1.7, 3)
    # fixed barrel: trapezoid shroud with rib and vents
    plate("shroud", [(66, 53), (80, 53), (172, 53), (178, 58), (178, 78), (172, 84), (64, 84), (78, 66)], 24, body,
          bevel=3.4, segments=3)
    box("rib", 64, 174, 84, 88, 11, body, bevel=0.8)
    for i in range(6):
        y = 82 + i * 14
        for s in (-1, 1):
            plate(f"vent{i}{s}", [(y, 74), (y + 9, 74), (y + 6, 80), (y - 3, 80)], 0.6, "bore", s * 12.0, 0)
    tube("barrel", 150, 181, 10.5, 6.4, small, z=68, depth=70)
    # ejection port, extractor, chambered round
    with part("slide"):
        plate("port", [(16, 68), (52, 68), (52, 80), (16, 80)], 1.0, "bore", 14.3, 0)
        lathe("round", [(20, 0), (20, 5.2), (46, 5.2), (50, 3.5), (50, 0)], "brass", 11.5, 73, 20)
        box("extractor", -2, 14, 70, 74, 1.6, small, 14.6, 0.4)
    # sights
    plate("front_sight", [(156, 87), (170, 87), (170, 95), (163, 95)], 3.4, small, bevel=0.4)
    with part("slide"):
        for s in (-1, 1):
            plate(f"rear_sight{s}", [(-38, 83), (-24, 83), (-26, 92), (-37, 92)], 4.6, small, s * 4.6, 0.5)
            lathe(f"dot{s}", [(-38.6, 0), (-38.6, 1.2), (-38, 1.2)], "red", s * 4.6, 88.5, 12)
    # hammer, safety, slide stop, magazine catch
    plate("hammer", [(-46, 56), (-40, 56), (-42, 70), (-50, 79), (-57, 78), (-55, 73), (-49, 68)], 8, small, bevel=1)
    with part("slide"):
        for s in (-1, 1):
            plate(f"safety{s}", [(-34, 60), (-20, 58), (-20, 63), (-32, 66)], 3, small, s * 15.4, 0.8)
    plate("slide_stop", [(24, 44), (56, 46), (56, 50), (24, 50)], 3, small, -13.4, 0.8)
    screw("pin", 88, 44, 12.5, 3)
    screw("pin2", -6, 40, 12.5, 2.4)
    # handle
    outline = [(-28, 30), (13, 28), (12, 10), (6, -18), (0, -52), (-6, -66), (-50, -66), (-52, -58), (-46, -28),
               (-40, 0), (-42, 18)]
    grip(outline, 31, handle, (-34, 14, -2, -50, -9))
    plate("backstrap", [(-42, 34), (-34, 34), (-36, 6), (-44, -28), (-50, -62), (-56, -62), (-52, -28), (-45, 0),
                        (-47, 18), (-58, 32), (-54, 38)], 16, body, bevel=2.4, segments=3)
    lathe("medallion_r", [(15.3, 0), (15.3, 6), (16.6, 5.4), (16.6, 0)], trim, z=17, axis="x", at=-15, sides=28)
    lathe("medallion_l", [(-15.3, 0), (-15.3, 6), (-16.6, 5.4), (-16.6, 0)], trim, z=17, axis="x", at=-15, sides=28)
    plate("well", [(-10, -60), (-45, -60), (-46, -66.4), (-10, -66.4)], 23, "bore", bevel=0)
    with part("magazine"):
        plate("magazine", [(-7, -65), (-49, -65), (-51, -74), (-2, -74)], 25, small, bevel=1.6)
        plate("mag_body", [(-11, -66), (-44, -66), (-30, 22), (3, 22)], 20, "steel", bevel=1.4)
        for i in range(5):
            lathe(f"mag_hole{i}", [(10, 0), (10.2, 2.2)], "brass", z=-48 + i * 13, axis="x", at=-33 + i * 2, sides=14)
        magazine_rounds(-24, 24, 5, 26)
    lathe("chamber", [(4, 0), (4, 8.5), (70, 8.5), (70, 0)], small, 0, 68, 28)
    moving((0, -13.5, 22), (0, -27.5, -66), (0, -28, -66), (0, -20, 70), 36)
    action((15, 34, 78), 36)
    guard(8, 62, 30, 34, body, 11)
    trigger(24, 29, small, 8)
    empty("muzzle", 182, 68)


def magnum():
    heavy_pistol("blued", "steel", "wood", "brass")


def gold_magnum():
    heavy_pistol("gold", "bright", "ivory", "gold")
    # inlaid scrolls along the slide and shroud
    for s in (-1, 1):
        for i, (y, z, r) in enumerate([(4, 66, 5.5), (92, 64, 5), (112, 66, 5), (132, 64, 5), (152, 66, 5)]):
            x = s * (14.7 if y < 60 else 12.1)
            strap(f"scroll{s}{i}", arc(y, z, r, 20, 330, 14), 0.7, 1.2, "bright", x, 0)
            strap(f"curl{s}{i}", arc(y + r * 0.35, z, r * 0.45, 180, -120, 10), 0.7, 1.0, "bright", x, 0)


def hand_cannon():
    """Oversized single-action revolver, five chambers."""
    axis, bore = 50, 72
    plate("frame", [(-32, 30), (-40, 44), (-36, 62), (-24, 84), (-12, 92), (76, 92), (84, 84), (84, 34), (74, 27),
                    (62, 27), (62, 82), (-2, 82), (-2, 30)], 24, "steel", bevel=2)
    box("frame_floor", -4, 78, 22, 30, 22, "steel", bevel=1.4)
    # cylinder with flutes and chambers
    drum = lathe("cylinder", [(1, 0), (1, 25), (3, 27), (56, 27), (60, 24), (60, 0)], "blued", 0, 54, 60, 0.5)
    cutters = []
    for i in range(5):
        a = math.radians(90 + 72 * i)
        x, z = 17 * math.cos(a), 54 + 17 * math.sin(a)
        lathe(f"case{i}", [(-1.4, 0), (-1.4, 7.6), (1.5, 7.6)], "brass", x, z, 24)
        lathe(f"primer{i}", [(-1.7, 0), (-1.7, 2.4), (-1.3, 2.4)], "bright", x, z, 14)
        a += math.radians(36)
        cutters.append(rod(f"flute{i}", (29 * math.cos(a), 24, 54 + 29 * math.sin(a)),
                           (29 * math.cos(a), 66, 54 + 29 * math.sin(a)), 6, "blued", 24))
        rod(f"notch{i}", (26.2 * math.cos(a - 0.4), 6, 54 + 26.2 * math.sin(a - 0.4)),
            (26.2 * math.cos(a - 0.4), 12, 54 + 26.2 * math.sin(a - 0.4)), 1.8, "bore", 10)
    cut(drum, cutters)
    # barrel, underlug, ejector rod
    lathe("barrel_root", [(80, 0), (80, 17), (92, 17), (96, 14.5), (96, 0)], "steel", 0, bore, 40)
    tube("barrel", 90, 262, 14, 8, "blued", z=bore, depth=90)
    lathe("muzzle_ring", [(236, 14), (236, 16.4), (254, 16.4), (256, 14)], "steel", 0, bore, 40)
    plate("lug", [(82, 36), (176, 36), (190, 44), (190, 62), (82, 62)], 14, "blued", bevel=2.4, segments=3)
    rod("ejector", (0, 176, 48), (0, 204, 48), 4, "bright")
    lathe("ejector_tip", [(202, 0), (202, 6), (208, 6), (210, 4), (210, 0)], "steel", 0, 48, 24)
    box("rib", 82, 248, 85, 90, 9, "blued", bevel=0.7)
    ribs("ribcut", 92, 226, 18, 89.4, 90.6, 9.2, "steel", 2)
    plate("front_sight", [(226, 89), (250, 89), (248, 104), (242, 104)], 4, "steel", bevel=0.6)
    lathe("bead", [(225, 0), (225.5, 2), (229, 2)], "brass", 0, 99, 14)
    for s in (-1, 1):
        plate(f"rear_sight{s}", [(-8, 91), (8, 91), (6, 99), (-6, 99)], 4, "blued", s * 4.4, 0.5)
    # hammer
    plate("hammer", [(-26, 62), (-14, 60), (-12, 80), (-24, 92), (-42, 102), (-50, 99), (-46, 93), (-32, 84)], 9, "steel",
          bevel=1.4)
    ribs("spur", -47, -38, 4, 98.5, 102.5, 9.6, "blued", 1.2)
    screw("frame_screw", 70, 40, 12, 3.6)
    screw("frame_screw2", -20, 48, 12, 3.6)
    plate("gate", [(-3, 40), (8, 40), (8, 68), (-3, 68)], 4, "blued", 13, 1.2)
    # plough handle
    grip([(-30, 34), (4, 26), (8, 12), (0, -14), (-10, -44), (-16, -64), (-24, -74), (-60, -70), (-66, -60), (-58, -34),
          (-48, -8), (-44, 16)], 33, "wood")
    plate("backstrap", [(-46, 44), (-36, 40), (-40, 14), (-46, -8), (-56, -34), (-64, -60), (-60, -72), (-24, -77),
                        (-22, -80), (-64, -77), (-71, -60), (-62, -32), (-52, -6), (-49, 18)], 17, "steel", bevel=1.6)
    lathe("med_r", [(16, 0), (16, 5.6), (17.4, 5), (17.4, 0)], "brass", z=10, axis="x", at=-20, sides=28)
    lathe("med_l", [(-16, 0), (-16, 5.6), (-17.4, 5), (-17.4, 0)], "brass", z=10, axis="x", at=-20, sides=28)
    guard(2, 60, 25, 33, "steel", 10)
    trigger(22, 24, "blued", 7)
    empty("muzzle", 263, bore)
    action((0, -4, 54), 0)


# ---- shotguns ---------------------------------------------------------------

def pump_shotgun():
    plate("receiver", [(-20, 30), (-34, 44), (-26, 74), (-8, 82), (168, 82), (174, 76), (174, 34), (160, 28)], 36, "blued",
          bevel=3, segments=3)
    plate("port", [(62, 56), (138, 56), (138, 74), (62, 74)], 1.0, "bore", 17.8, 0)
    with part("bolt"):
        plate("bolt", [(66, 58), (112, 58), (112, 72), (66, 72)], 1.6, "bright", 17.6, 0.6)
    action((20, 100, 65), 80)
    lathe("shell", [(114, 0), (114, 8), (136, 8), (136, 0)], "red", 11.4, 65, 20)
    tube("barrel", 168, 640, 12.5, 9.4, "blued", z=66, depth=120)
    tube("magazine", 168, 560, 14, 0.1, "blued", z=38, depth=0.5)
    lathe("mag_cap", [(556, 14), (558, 16.5), (580, 16.5), (588, 11), (590, 0)], "steel", 0, 38, 36)
    ribs("cap_grip", 561, 577, 6, 24, 52, 30, "blued", 1.4)
    strap("band", arc(540, 52, 1, 90, 90, 1) + [(540, 24)], 34, 14, "steel", bevel=2)
    # rib and beads
    box("rib", 176, 632, 80.5, 83, 7, "blued", bevel=0.4)
    for i in range(16):
        box(f"post{i}", 184 + i * 28, 190 + i * 28, 77, 81, 4, "blued", bevel=0.3)
    lathe("bead", [(626, 0), (626, 2.6), (632, 2.6), (633, 0)], "brass", 0, 86, 16)
    # pump: grooved wood on steel bars
    with part("slide"):
        lathe("pump", [(288, 15), (288, 21), (294, 24.5), (424, 24.5), (438, 20), (440, 15)], "wood", 0, 39, 44, 1.2)
        for i in range(11):
            y = 304 + i * 11
            lathe(f"groove{i}", [(y, 24), (y, 25.4), (y + 6, 25.4), (y + 6, 24)], "wood", 0, 39, 44, 0.6)
        for s in (-1, 1):
            box(f"bar{s}", 170, 292, 36, 44, 3, "steel", s * 15.5, 0.6)
    # stock with a pistol wrist
    grip([(-16, 74), (-22, 34), (4, 26), (0, 6), (-12, -10), (-34, -22), (-58, -18), (-74, 2), (-120, 6), (-352, -52),
          (-356, 52), (-140, 62), (-84, 58), (-48, 66)], 38, "wood")
    plate("butt", [(-352, -54), (-372, -56), (-378, 0), (-374, 54), (-355, 54)], 38, "rubber", bevel=5, segments=4)
    ribs("butt_line", -363, -356, 2, -52, 52, 39, "bright", 1.2)
    guard(6, 74, 29, 32, "blued", 12)
    trigger(30, 28, "steel", 8)
    screw("pin", 40, 42, 18, 3)
    screw("pin2", 150, 42, 18, 3)
    box("saddle", 24, 142, 44, 50, 3, "dark", -19.5, 0.8)
    for i in range(6):
        y = 34 + i * 18
        lathe(f"spare{i}", [(28, 0), (28, 8.4), (34, 8.4), (34, 7.6), (76, 7.6), (77, 0)], "red", -27, 0, 24, axis="z",
              at=y)
        lathe(f"spare_base{i}", [(26, 0), (26, 9), (28, 9), (28, 8), (37, 8), (37, 7.6)], "brass", -27, 0, 24, axis="z",
              at=y)
    empty("muzzle", 641, 66)


def auto_shotgun():
    """Box-fed semi-automatic with a shroud and drum."""
    plate("receiver", [(-30, 30), (-40, 40), (-40, 78), (-30, 88), (190, 88), (198, 80), (198, 40), (186, 30)], 42, "dark",
          bevel=3, segments=3)
    plate("port", [(70, 60), (146, 60), (146, 80), (70, 80)], 1.0, "bore", 20.8, 0)
    with part("bolt"):
        plate("bolt", [(74, 62), (124, 62), (124, 78), (74, 78)], 2, "steel", 20.4, 0.6)
    action((23, 108, 70), 50)
    with part("slide"):
        rod("handle", (20, 96, 72), (44, 96, 72), 5, "steel")
    box("handle_slot", 42, 102, 69, 75, 1.0, "bore", 20.9, 0)
    box("well", 84, 152, 29.4, 32, 32, "bore", bevel=0)
    moving((0, 118, 52), (0, 118, 28), (0, 118, -40), (36, 96, 72), 50)
    box("top_rail", -26, 300, 88, 93, 18, "dark", bevel=0.6)
    ribs("rail", -22, 292, 28, 93, 97, 21, "dark", 5.4)
    # shroud with vents over the barrel
    plate("shroud", [(196, 38), (430, 38), (438, 46), (438, 82), (430, 88), (196, 88)], 40, "polymer", bevel=6, segments=4)
    for i in range(7):
        y = 216 + i * 30
        for s in (-1, 1):
            plate(f"slot{i}{s}", [(y, 58), (y + 18, 58), (y + 24, 70), (y + 6, 70)], 0.8, "bore", s * 20.0, 0)
    tube("barrel", 430, 560, 13, 9.4, "blued", z=66, depth=120)
    lathe("brake", [(520, 13), (520, 18), (556, 18), (560, 15), (560, 9.6)], "steel", 0, 66, 36)
    for i in range(3):
        for s in (-1, 1):
            box(f"brake{i}{s}", 525 + i * 10, 531 + i * 10, 60, 72, 1.4, "bore", s * 17.6, 0)
    lathe("gas_plug", [(436, 12), (470, 12), (474, 9), (474, 0)], "steel", 0, 44, 30)
    # drum magazine
    with part("magazine"):
        lathe("drum", [(-33, 0), (-33, 46), (-28, 52), (28, 52), (33, 46), (33, 0)], "polymer", z=-18, axis="x", at=118,
              sides=52)
        for s in (-1, 1):
            lathe(f"hub{s}", [(s * 33, 0), (s * 33, 16), (s * 37, 14), (s * 37, 0)], "steel", z=-18, axis="x", at=118, sides=30)
            for k in range(8):
                a = math.radians(45 * k)
                strap(f"spoke{s}{k}", [(118 + 19 * math.cos(a), -18 + 19 * math.sin(a)),
                                       (118 + 42 * math.cos(a), -18 + 42 * math.sin(a))], 2.4, 5, "polymer", s * 33.4, 0.8)
        box("feed", 86, 150, 20, 34, 30, "polymer", bevel=2)
        box("feed_top", 90, 146, 30, 48, 25, "polymer", bevel=1.5)
        magazine_rounds(92, 50, 8, 52)
    grip([(-24, 34), (18, 32), (12, 10), (4, -20), (-4, -58), (-10, -66), (-46, -64), (-48, -54), (-38, -18), (-34, 8)], 32,
         "rubber", (-28, 14, 0, -48, -10))
    # skeleton stock
    plate("stock_top", [(-38, 74), (-38, 58), (-250, 52), (-250, 72)], 22, "dark", bevel=3)
    plate("stock_low", [(-38, 46), (-38, 36), (-226, -30), (-250, -30), (-250, -14)], 18, "dark", bevel=3)
    plate("butt", [(-248, -44), (-272, -44), (-276, 0), (-272, 78), (-248, 78)], 34, "rubber", bevel=5, segments=4)
    strap("fore_grip", [(300, 38), (296, 0), (290, -34)], 28, 26, "rubber", bevel=7)
    guard(10, 74, 32, 32, "dark", 13)
    trigger(32, 31, "steel", 8)
    plate("front_sight", [(410, 88), (430, 88), (424, 108), (416, 108)], 5, "steel", bevel=0.6)
    screw("pin", 6, 44, 21, 3.4)
    screw("pin2", 176, 44, 21, 3.4)
    empty("muzzle", 561, 66)


# ---- automatic weapons --------------------------------------------------------

def machine_pistol():
    plate("receiver", [(-46, 34), (-52, 42), (-52, 78), (-46, 84), (128, 84), (136, 76), (136, 40), (128, 34)], 34, "dark",
          bevel=2.4, segments=3)
    plate("port", [(30, 58), (72, 58), (72, 74), (30, 74)], 1.0, "bore", 16.8, 0)
    with part("bolt"):
        plate("bolt", [(33, 60), (56, 60), (56, 72), (33, 72)], 1.8, "bright", 16.5, 0.6)
    action((19, 51, 66), 46)
    ribs("cooling", 88, 124, 6, 48, 72, 35, "dark", 2.4, 2)
    with part("slide"):
        lathe("knob", [(82, 0), (82, 5), (90, 5), (94, 8), (102, 8), (103, 0)], "steel", 0, 0, 24, axis="z", at=60)
    box("knob_slot", 4, 70, 84, 84.8, 7, "bore", bevel=0)
    tube("barrel", 134, 182, 8, 4.6, "blued", z=62, depth=60)
    lathe("nut", [(134, 14), (144, 14), (146, 11), (146, 8)], "steel", 0, 62, 8)
    lathe("suppressor", [(160, 8), (160, 17), (163, 18.5), (300, 18.5), (304, 16), (304, 5)], "blued", 0, 62, 44, 0.6)
    lathe("supp_bore", [(304, 5), (260, 5), (260, 0)], "bore", 0, 62, 24)
    for i in range(3):
        lathe(f"supp_ring{i}", [(176 + i * 8, 18.3), (176 + i * 8, 19.4), (180 + i * 8, 19.4), (180 + i * 8, 18.3)], "steel",
              0, 62, 44)
    # magazine through the grip
    grip([(-26, 38), (22, 38), (18, 12), (13, -20), (8, -56), (-38, -56), (-36, -20), (-30, 10)], 31, "polymer",
         (-24, 18, 10, -44, -5))
    with part("magazine"):
        plate("magazine", [(5, -54), (-34, -54), (-46, -166), (-8, -170)], 21, "blued", bevel=1.6)
        plate("mag_foot", [(-5, -167), (-49, -163), (-51, -172), (-5, -177)], 26, "polymer", bevel=2)
        plate("mag_body", [(13, 28), (-24, 28), (-33, -56), (4, -56)], 19, "blued", bevel=1.4)
        magazine_rounds(-18, 30, 5, 27)
    plate("well", [(7, -50), (-37, -50), (-37, -56.4), (7, -56.4)], 24, "bore", bevel=0)
    moving((0, -5.5, 28), (0, -14.7, -56), (0, -26, -130), (0, 60, 94), 46)
    guard(18, 74, 36, 34, "dark", 12)
    trigger(34, 35, "steel", 8)
    for s in (-1, 1):
        plate(f"selector{s}", [(-20, 44), (-4, 46), (-4, 50), (-18, 52)], 3, "steel", s * 18, 0.8)
        # folding wire stock
        rod(f"wire{s}", (s * 13, -50, 70), (s * 13, -190, 66), 3.4, "steel")
        rod(f"wire_drop{s}", (s * 13, -190, 66), (s * 13, -206, 0), 3.4, "steel")
    rod("wire_butt", (-14, -206, 0), (14, -206, 0), 3.4, "steel")
    rod("wire_top", (-14, -190, 66), (14, -190, 66), 3.4, "steel")
    plate("front_sight", [(116, 84), (130, 84), (126, 98), (120, 98)], 4, "steel", bevel=0.6)
    for s in (-1, 1):
        plate(f"rear_sight{s}", [(-44, 84), (-34, 84), (-36, 96), (-42, 96)], 4, "steel", s * 5.4, 0.6)
    screw("pin", -30, 60, 17, 3)
    screw("pin2", 110, 42, 17, 2.6)
    empty("muzzle", 305, 62)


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

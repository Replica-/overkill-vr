"""Small modelling kit for the weapons. Dimensions in millimetres.

Blender axes: x right, y forward (muzzle), z up; the origin is where the palm closes on the grip.
"""
import contextlib
import math

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

MM = 0.001

# name: base colour (sRGB 0..1), metal, roughness, worn-edge colour or None
MATERIALS = {
    "steel": ((0.36, 0.37, 0.39), 1.0, 0.34, (0.66, 0.67, 0.69)),
    "blued": ((0.17, 0.18, 0.21), 1.0, 0.30, (0.50, 0.51, 0.54)),
    "dark": ((0.10, 0.10, 0.11), 0.7, 0.55, (0.34, 0.34, 0.35)),
    "bright": ((0.78, 0.78, 0.80), 1.0, 0.18, (0.92, 0.92, 0.93)),
    "gold": ((0.96, 0.74, 0.30), 1.0, 0.22, (1.0, 0.88, 0.55)),
    "brass": ((0.80, 0.62, 0.30), 1.0, 0.30, (0.93, 0.80, 0.50)),
    "wood": ((0.29, 0.15, 0.085), 0.0, 0.40, (0.43, 0.25, 0.15)),
    "ivory": ((0.90, 0.86, 0.76), 0.0, 0.32, None),
    "rubber": ((0.09, 0.09, 0.09), 0.0, 0.80, (0.17, 0.17, 0.17)),
    "polymer": ((0.14, 0.145, 0.14), 0.0, 0.62, (0.25, 0.255, 0.25)),
    "olive": ((0.29, 0.31, 0.20), 0.0, 0.62, (0.43, 0.45, 0.32)),
    "red": ((0.62, 0.08, 0.06), 0.0, 0.45, (0.80, 0.25, 0.20)),
    "bore": ((0.015, 0.015, 0.015), 0.2, 0.95, None),
    "string": ((0.75, 0.70, 0.58), 0.0, 0.85, None),
    # Light, not surfaces: colour, brightness, and how much it fades towards its outline.
    "flame_core": ((1.00, 0.96, 0.82), 1.0, 0.10, None),
    "flame_mid": ((1.00, 0.72, 0.26), 0.75, 0.18, None),
    "flame_outer": ((1.00, 0.40, 0.09), 0.55, 0.25, None),
    "flame_glow": ((1.00, 0.52, 0.18), 0.30, 0.42, None),
    "laser": ((1.00, 0.08, 0.05), 0.55, 0.0, None),
    "reticle": ((1.00, 0.16, 0.10), 1.0, 0.0, None),
}


PART = "body"   # part of the objects being made: body, magazine, slide or bolt
ANCHORS = {}    # how the parts move, see moving()


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    ANCHORS.clear()


@contextlib.contextmanager
def part(name):
    """Objects made inside belong to a part that the game moves on its own."""
    global PART
    PART = name
    yield
    PART = "body"


def moving(top, well, hold, slide, travel):
    """Reload points, (x, y, z) each: top of the seated magazine, the same point just as it leaves the
    well, where the hand holds the magazine, where the hand grips the slide; travel is the slide's way back."""
    ANCHORS.update(top=top, well=well, hold=hold, slide=slide, travel=travel)


def action(eject, travel, slide=True):
    """What a shot does: cases leave at eject (x, y, z); the bolt goes back by travel, and the slide too or not."""
    ANCHORS.update(eject=eject, cycle=travel, cycle_slide=1 if slide else 0)


def flame(name, start, direction, length, radius, mat, seed, wobble=0.35):
    """Tongue of fire: a drop that is round at the start, torn into a point at the end."""
    axis = Vector(direction).normalized()
    side = axis.orthogonal().normalized()
    up = axis.cross(side)
    rings, sides = 18, 24
    bm = bmesh.new()
    rows = []
    for i in range(1, rings):
        t = i / rings
        r = radius * math.sin(math.pi * t ** 0.55) ** 0.8
        row = []
        for j in range(sides):
            a = 2 * math.pi * j / sides
            d = side * math.cos(a) + up * math.sin(a)
            p = d * 1.3 + axis * (t * 2.6) + Vector((seed * 7.1, seed * 3.3, 0))
            row.append(bm.verts.new(Vector(start) + axis * length * t +
                                    d * r * (1 + wobble * (0.4 + t) * 1.6 * noise.noise(p))))
        rows.append(row)
    ends = [bm.verts.new(Vector(start) + axis * length * k) for k in (0, 1)]
    for a, b in zip(rows, rows[1:]):
        for j in range(sides):
            bm.faces.new((a[j], a[(j + 1) % sides], b[(j + 1) % sides], b[j]))
    for j in range(sides):
        bm.faces.new((ends[0], rows[0][(j + 1) % sides], rows[0][j]))
        bm.faces.new((ends[1], rows[-1][j], rows[-1][(j + 1) % sides]))
    return _finish(name, bm, mat, 0)


def material(name):
    mat = bpy.data.materials.get(name)
    if mat:
        return mat
    edge = name.endswith("_edge")
    colour, metal, rough, worn = MATERIALS[name[:-5] if edge else name]
    if edge:
        colour, rough = worn, max(rough - 0.06, 0.12)
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    linear = [c ** 2.2 for c in colour]
    bsdf = next(n for n in mat.node_tree.nodes if n.type == "BSDF_PRINCIPLED")
    bsdf.inputs["Base Color"].default_value = (*linear, 1)
    bsdf.inputs["Metallic"].default_value = metal
    bsdf.inputs["Roughness"].default_value = rough
    mat.diffuse_color = (*linear, 1)
    mat["base"], mat["metal"], mat["rough"] = list(colour), metal, rough
    return mat


def _finish(name, bm, mat, bevel, segments=2, limit=35):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.transform(Matrix.Scale(MM, 4))
    mesh.materials.append(material(mat))
    obj = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(obj)
    obj["part"] = PART
    for poly in mesh.polygons:
        poly.use_smooth = True
    if bevel:
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel * MM
        mod.segments = segments
        mod.limit_method = "ANGLE"
        mod.angle_limit = math.radians(limit)
        mod.use_clamp_overlap = True
        if MATERIALS[mat][3]:
            mesh.materials.append(material(mat + "_edge"))
            mod.material = 1
    mod = obj.modifiers.new("Normals", "WEIGHTED_NORMAL")
    mod.keep_sharp = True
    return obj


def plate(name, points, width, mat, x=0.0, bevel=1.2, segments=2):
    """Side outline [(y, z), ...] given a thickness, centred on x."""
    bm = bmesh.new()
    sides = [[bm.verts.new((x + s * width / 2, y, z)) for y, z in points] for s in (-1, 1)]
    bm.faces.new(sides[0])
    bm.faces.new(list(reversed(sides[1])))
    n = len(points)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((sides[0][i], sides[1][i], sides[1][j], sides[0][j]))
    return _finish(name, bm, mat, bevel, segments)


def box(name, y0, y1, z0, z1, width, mat, x=0.0, bevel=1.0):
    return plate(name, [(y0, z0), (y1, z0), (y1, z1), (y0, z1)], width, mat, x, bevel)


def lathe(name, profile, mat, x=0.0, z=0.0, sides=40, bevel=0.0, axis="y", at=0.0):
    """Turned part: [(position along axis, radius), ...]. Radius 0 closes an end."""
    bm = bmesh.new()

    def point(a, r, t):
        u, v = r * math.cos(t), r * math.sin(t)
        if axis == "y":
            return (x + u, a, z + v)
        if axis == "x":
            return (a, at + u, z + v)
        return (x + u, at + v, a)

    rings = []
    for a, r in profile:
        if r <= 0:
            rings.append([bm.verts.new(point(a, 0, 0))])
        else:
            rings.append([bm.verts.new(point(a, r, 2 * math.pi * i / sides)) for i in range(sides)])
    for p, q in zip(rings, rings[1:]):
        for i in range(sides):
            j = (i + 1) % sides
            ring = [p[i % len(p)], p[j % len(p)], q[j % len(q)], q[i % len(q)]]
            face = list(dict.fromkeys(ring))
            if len(face) > 2:
                bm.faces.new(face)
    return _finish(name, bm, mat, bevel, 2, 40)


def tube(name, y0, y1, outer, inner, mat, x=0.0, z=0.0, depth=60, sides=40, crown=1.2):
    """Barrel with an open, dark bore at the muzzle end (y1)."""
    lathe(name, [(y0, 0), (y0, outer), (y1 - crown, outer), (y1, outer - crown), (y1, inner)], mat, x, z, sides)
    lathe(name + "_bore", [(y1, inner), (y1 - depth, inner), (y1 - depth, 0)], "bore", x, z, sides)


def rod(name, a, b, radius, mat, sides=16):
    a, b = Vector(a), Vector(b)
    turn = (b - a).to_track_quat("Z", "Y").to_matrix()
    bm = bmesh.new()
    ends = [[bm.verts.new(p + turn @ Vector((radius * math.cos(2 * math.pi * i / sides),
                                            radius * math.sin(2 * math.pi * i / sides), 0)))
             for i in range(sides)] for p in (a, b)]
    for i in range(sides):
        j = (i + 1) % sides
        bm.faces.new((ends[0][i], ends[0][j], ends[1][j], ends[1][i]))
    bm.faces.new(list(reversed(ends[0])))
    bm.faces.new(ends[1])
    return _finish(name, bm, mat, 0)


def strap(name, path, width, thick, mat, x=0.0, bevel=0.8, closed=False):
    """Flat band following a side path [(y, z), ...]: trigger guards, triggers, slings."""
    pts = [Vector(p) for p in path]
    n = len(pts)
    outer, inner = [], []
    for i, p in enumerate(pts):
        before = pts[i - 1] if i or closed else p
        after = pts[(i + 1) % n] if i < n - 1 or closed else p
        d = (after - before).normalized()
        side = Vector((-d.y, d.x)) * thick / 2
        outer.append(tuple(p + side))
        inner.append(tuple(p - side))
    if not closed:
        return plate(name, outer + list(reversed(inner)), width, mat, x, bevel)
    bm = bmesh.new()
    v = [[bm.verts.new((x + s * width / 2, *q)) for q in ring] for ring in (outer, inner) for s in (-1, 1)]
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((v[0][i], v[0][j], v[1][j], v[1][i]))
        bm.faces.new((v[2][i], v[3][i], v[3][j], v[2][j]))
        bm.faces.new((v[0][i], v[2][i], v[2][j], v[0][j]))
        bm.faces.new((v[1][i], v[1][j], v[3][j], v[3][i]))
    return _finish(name, bm, mat, bevel)


def arc(cy, cz, r, a0, a1, steps=10, ry=None):
    """Points on an arc, degrees, for outlines."""
    ry = ry or r
    return [(cy + r * math.cos(math.radians(a0 + (a1 - a0) * i / steps)),
             cz + ry * math.sin(math.radians(a0 + (a1 - a0) * i / steps))) for i in range(steps + 1)]


def ribs(name, y0, y1, count, z0, z1, width, mat, thick=1.6, lean=0.0, x=0.0):
    """Row of raised ribs: slide serrations, pump grooves, magazine ribs."""
    for i in range(count):
        y = y0 + (y1 - y0) * i / max(count - 1, 1)
        plate(f"{name}{i}", [(y, z0), (y + thick, z0), (y + thick + lean, z1), (y + lean, z1)], width, mat, x, 0.4, 1)


def screw(name, y, z, half, r=3.2, mat="bright"):
    """Screw heads on both sides of a part of the given half width."""
    for s in (-1, 1):
        lathe(f"{name}{s}", [(s * half, 0), (s * half, r), (s * (half + 0.9), r - 0.5), (s * (half + 0.9), 0)], mat,
              z=z, axis="x", at=y, sides=20)
        box(f"{name}slot{s}", y - r * 0.75, y + r * 0.75, z - 0.45, z + 0.45, 0.5, "bore", s * (half + 0.95), 0)


def trigger(y, z, mat="steel", width=7, size=1.0):
    strap("trigger", [(y + 3 * size, z), (y + 1 * size, z - 8 * size), (y + 2 * size, z - 15 * size),
                      (y + 6 * size, z - 21 * size)], width, 4.2, mat)


def guard(y0, y1, z, drop, mat="steel", width=9, thick=3.4):
    strap("guard", [(y0, z), (y0 + 1, z - drop * 0.7), (y0 + 8, z - drop), (y1 - 12, z - drop),
                    (y1 - 3, z - drop * 0.75), (y1, z)], width, thick, mat)


def grip(points, width, mat, checker=None):
    """Handle with rounded edges; checker = (y0, z0, y1, z1, lean) adds raised diamonds."""
    plate("grip", points, width, mat, bevel=width * 0.26, segments=5)
    if checker:
        y0, z0, y1, z1, lean = checker
        rows, cols = 13, 7
        for s in (-1, 1):
            for r in range(rows):
                for c in range(cols):
                    t = (r + 0.5) / rows
                    y = y0 + (y1 - y0) * (c + (0.75 if r % 2 else 0.25)) / cols + lean * t
                    z = z0 + (z1 - z0) * t
                    plate(f"chk{s}{r}_{c}", [(y - 1.5, z), (y, z - 2.0), (y + 1.5, z), (y, z + 2.0)], 1.2, mat,
                          s * (width / 2 + 0.1), 0.35, 1)


def cut(obj, cutters):
    """Subtract the cutters from obj, before its bevel."""
    for c in cutters:
        mod = obj.modifiers.new("Cut", "BOOLEAN")
        mod.operation, mod.solver, mod.object = "DIFFERENCE", "EXACT", c
        obj.modifiers.move(len(obj.modifiers) - 1, 0)
        c.hide_render = True
        c.display_type = "WIRE"
        c["cutter"] = True


def empty(name, y, z, x=0.0):
    obj = bpy.data.objects.new(name, None)
    obj.location = (x * MM, y * MM, z * MM)
    obj.empty_display_size = 0.02
    bpy.context.collection.objects.link(obj)

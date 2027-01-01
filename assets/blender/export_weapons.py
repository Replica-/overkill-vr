"""Build weapons, save .blend files, export .owm models and render previews.

blender -b --factory-startup -P export_weapons.py -- [--preview] [name ...]
"""
import math
import pathlib
import random
import struct
import sys

import bpy
from mathutils import Vector, noise
from mathutils.bvhtree import BVHTree

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import kit  # noqa: E402
import private  # noqa: E402
import weapons  # noqa: E402

ROOT = HERE.parent.parent
PARTS = ["body", "magazine", "slide", "bolt"]
MODELS, PREVIEWS = ROOT / "assets" / "weapons", ROOT / "out" / "previews"


def collect():
    """[(corner positions, corner normals, material)] of every triangle, modifiers applied, and their parts."""
    graph = bpy.context.evaluated_depsgraph_get()
    tris, parts = [], []
    for obj in bpy.context.scene.objects:
        if obj.type != "MESH" or obj.get("cutter"):
            continue
        ev = obj.evaluated_get(graph)
        mesh = ev.to_mesh()
        mesh.calc_loop_triangles()
        normals = mesh.corner_normals
        turn = obj.matrix_world.to_3x3()
        for t in mesh.loop_triangles:
            if t.area < 1e-12:
                continue
            mat = mesh.materials[t.material_index]
            parts.append(PARTS.index(obj["part"]))
            tris.append(([obj.matrix_world @ mesh.vertices[v].co for v in t.vertices],
                         [(turn @ normals[i].vector).normalized() for i in t.loops], mat))
        ev.to_mesh_clear()
    return tris, parts


def grained(tris, parts):
    """Wood cut into small pieces, so that its streaks can be painted on the corners."""
    out, own = [], []
    for (points, normals, mat), part in zip(tris, parts):
        todo = [(list(points), list(normals))]
        while todo:
            p, n = todo.pop()
            i = max(range(3), key=lambda k: (p[k] - p[(k + 1) % 3]).length)
            j, k = (i + 1) % 3, (i + 2) % 3
            if mat.name not in kit.GRAIN or (p[i] - p[j]).length < 0.0026:
                out.append((p, n, mat))
                own.append(part)
                continue
            mid, turn = (p[i] + p[j]) / 2, (n[i] + n[j]).normalized()
            todo += [([p[i], mid, p[k]], [n[i], turn, n[k]]), ([mid, p[j], p[k]], [turn, n[j], n[k]])]
    return out, own


def paint(mat, p):
    """Base colour at a point."""
    if mat.name not in kit.GRAIN:
        return mat["base"]
    dark, lean = kit.GRAIN[mat.name]
    across = p.y - p.z * lean
    k = 0.5 + 0.5 * noise.noise(Vector((p.x * 90, across * 330 + 1.5 * noise.noise(p * 40), p.z * 22)))
    k = min(max((k - 0.25) * 1.7 + 0.2 * noise.noise(Vector((p.x * 200, across * 900, p.z * 50))), 0), 1)
    return [d + (b - d) * k for d, b in zip(dark, mat["base"])]


def occlusion(tris):
    """Ambient occlusion per (position, normal), by ray casting."""
    verts = [p for t in tris for p in t[0]]
    tree = BVHTree.FromPolygons(verts, [(i, i + 1, i + 2) for i in range(0, len(verts), 3)])
    rng = random.Random(1)
    dirs = []
    for _ in range(24):
        z, a = 2 * rng.random() - 1, 2 * math.pi * rng.random()
        r = math.sqrt(1 - z * z)
        dirs.append(Vector((r * math.cos(a), r * math.sin(a), z)))
    cache = {}

    def at(p, n):
        key = tuple(round(c, 4) for c in p) + tuple(round(c, 1) for c in n)
        if key not in cache:
            hit = total = 0.0
            start = p + n * 0.0006
            for d in dirs:
                d = (d + n * 1.02).normalized()  # cosine weighted around the normal
                dist = tree.ray_cast(start, d, 0.05)[3]
                total += 1
                if dist is not None:
                    hit += 1 - dist / 0.05
            cache[key] = 1 - 0.85 * hit / total
        return cache[key]

    return at


def export(name, tris, parts):
    index, verts, order, ranges = {}, [], [], []
    own = [[t for t, p in zip(tris, parts) if p == k] for k in range(len(PARTS))]
    everything = occlusion(tris)
    for k in range(len(PARTS)):
        ranges.append(len(order))
        # A magazine is also seen on its own, so the gun around it must not darken it.
        add(own[k], occlusion(own[k]) if k == 1 and own[k] else everything, index, verts, order)
        ranges.append(len(order) - ranges[-1])
    a = kit.ANCHORS
    points = [a.get(k, (0, 0, 0)) for k in ("top", "well", "hold", "slide")]
    anchors = [c * kit.MM for x, y, z in points for c in (x, z, -y)] + [a.get("travel", 0) * kit.MM]
    mouth = bpy.data.objects.get("muzzle")
    mouth = [c / kit.MM for c in mouth.location] if mouth else (0, 0, 0)
    anchors += [c * kit.MM for x, y, z in (mouth, a.get("eject", (0, 0, 0))) for c in (x, z, -y)]
    anchors += [a.get("cycle", 0) * kit.MM, a.get("cycle_slide", 0)]
    MODELS.mkdir(parents=True, exist_ok=True)
    data = (b"OWM3" + struct.pack("<2I", len(verts), len(order)) + struct.pack("<8I", *ranges) +
            struct.pack("<21f", *anchors) + b"".join(verts) + struct.pack(f"<{len(order)}I", *order))
    (MODELS / f"{name}.owm").write_bytes(data)
    size = [max(p[i] for t in tris for p in t[0]) - min(p[i] for t in tris for p in t[0]) for i in range(3)]
    print(f"OWM {name}: {len(tris)} triangles ({', '.join(str(r // 3) for r in ranges[1::2])}), "
          f"{size[1] * 1000:.0f} x {size[0] * 1000:.0f} x {size[2] * 1000:.0f} mm (length x width x height)")


def add(tris, ao, index, verts, order):
    for points, normals, mat in tris:
        extra = (int(255 * mat["metal"] + 0.5), int(255 * mat["rough"] + 0.5), 0, 0)
        for p, n in zip(points, normals):
            base = [int(255 * c + 0.5) for c in paint(mat, p)]
            # Blender x right, y forward, z up -> x right, y up, -z forward
            v = struct.pack("<6f8B", p.x, p.z, -p.y, n.x, n.z, -n.y, *base, int(255 * ao(p, n) + 0.5), *extra)
            if v not in index:
                index[v] = len(verts)
                verts.append(v)
            order.append(index[v])


def preview(name, tris, folder=None, back=None, room=1):
    """A quick look in out/previews, or with a folder a finished picture rendered on the processor."""
    scene = bpy.context.scene
    lo = Vector([min(p[i] for t in tris for p in t[0]) for i in range(3)])
    hi = Vector([max(p[i] for t in tris for p in t[0]) for i in range(3)])
    centre, reach = (lo + hi) / 2, (hi - lo).length
    world = bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    sky = next(n for n in world.node_tree.nodes if n.type == "BACKGROUND")
    sky.inputs[0].default_value = (back, back, back, 1) if back else (0.30, 0.31, 0.34, 1)
    for i, (d, power, size) in enumerate([((1, 0.4, 1.4), 30, 0.8), ((0.6, -1.2, 0.4), 14, 0.6), ((-1, 0.2, 0.9), 16, 1.0)]):
        light = bpy.data.lights.new(f"key{i}", "AREA")
        light.energy, light.size = power * reach * reach, size * reach
        obj = bpy.data.objects.new(f"key{i}", light)
        obj.location = centre + Vector(d).normalized() * reach * 1.3
        obj.rotation_euler = (centre - obj.location).to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(obj)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    cam.data.lens = 70
    cam.location = centre + Vector((1, -0.38, 0.36)).normalized() * reach * 2.35 * room
    cam.rotation_euler = (centre - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam
    engines = [e.identifier for e in scene.render.bl_rna.properties["engine"].enum_items]
    scene.render.engine = next((e for e in ("BLENDER_EEVEE", "BLENDER_EEVEE_NEXT") if e in engines), engines[0])
    scene.render.resolution_x, scene.render.resolution_y = 800, 450
    if folder:
        scene.render.engine = "CYCLES"
        scene.cycles.device = "CPU"
        scene.cycles.samples = 48
        scene.cycles.use_denoising = True
        scene.render.image_settings.file_format = "JPEG"
        scene.render.image_settings.quality = 88
    folder = folder or PREVIEWS
    folder.mkdir(parents=True, exist_ok=True)
    scene.render.filepath = str(folder / f"{name}{scene.render.file_extension}")
    bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    names = [a for a in args if not a.startswith("--")] or list(weapons.ALL)
    for name in names:
        kit.reset()
        weapons.ALL[name]()
        bpy.context.view_layer.update()
        bpy.ops.wm.save_as_mainfile(filepath=str(HERE / f"{name}.blend"), compress=True)
        private.clean_file(HERE / f"{name}.blend")
        tris, parts = grained(*collect())
        export(name, tris, parts)
        if "--preview" in args:
            if "--apart" in args and kit.ANCHORS:  # magazine half out, slide back
                a = kit.ANCHORS
                out = (Vector(a["well"]) - Vector(a["top"])) * kit.MM * 1.3
                for obj in bpy.context.scene.objects:
                    if obj.get("part") == "magazine":
                        obj.location += out
                    if obj.get("part") == "slide":
                        obj.location.y -= a["travel"] * kit.MM
            preview(name, tris)


if __name__ == "__main__":
    main()

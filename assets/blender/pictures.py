"""Renders a model for the README, on the processor only:
blender -b -t 4 --factory-startup --python assets/blender/pictures.py -- magnum"""
import pathlib
import sys

import bpy
import mathutils

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import export_weapons  # noqa: E402


def spread(offsets):
    """Parts that share the origin, as only one is shown at a time, moved apart in mm; the others go."""
    for obj in list(bpy.data.objects):
        if obj.get("part", "body") not in offsets or "glow" in obj.name:
            bpy.data.objects.remove(obj)
        else:
            obj.matrix_world.translation += mathutils.Vector(offsets[obj.get("part", "body")]) / 1000


def glowing(mat):
    """The look of psGlow in weapons.cpp: adds light, most where the surface faces the camera."""
    tree = mat.node_tree
    tree.nodes.clear()
    add = tree.nodes.new
    facing, turned, power = add("ShaderNodeLayerWeight"), add("ShaderNodeMath"), add("ShaderNodeMath")
    turned.operation, turned.inputs[0].default_value = "SUBTRACT", 1
    power.operation, power.inputs[1].default_value = "POWER", mat["rough"] * 8
    scale, light = add("ShaderNodeMath"), add("ShaderNodeEmission")
    scale.operation, scale.inputs[1].default_value = "MULTIPLY", mat["metal"]
    light.inputs["Color"].default_value = mat.diffuse_color
    both, out = add("ShaderNodeAddShader"), add("ShaderNodeOutputMaterial")
    for a, b in ((facing.outputs["Facing"], turned.inputs[1]), (turned.outputs[0], power.inputs[0]),
                 (power.outputs[0], scale.inputs[0]), (scale.outputs[0], light.inputs["Strength"]),
                 (light.outputs[0], both.inputs[0]), (add("ShaderNodeBsdfTransparent").outputs[0], both.inputs[1]),
                 (both.outputs[0], out.inputs["Surface"])):
        tree.links.new(a, b)


for name in sys.argv[sys.argv.index("--") + 1:]:
    bpy.ops.wm.open_mainfile(filepath=str(HERE / f"{name}.blend"))
    if name == "casings":
        spread({"body": (0, -62, 0), "magazine": (0, 0, 0), "slide": (0, 68, 0)})
    if name == "flash":
        spread({"body": (0, 0, 0), "slide": (0, 330, 0)})
        for mat in bpy.data.materials:
            if mat.node_tree and "rough" in mat:
                glowing(mat)
        bpy.context.scene.cycles.transparent_max_bounces = 64
    bpy.context.view_layer.update()
    tris, _ = export_weapons.collect()
    export_weapons.preview(name, tris, HERE.parent.parent / "docs" / "models",
                           back=0.01 if name == "flash" else None, room=1.45 if "glove" in name else 1)

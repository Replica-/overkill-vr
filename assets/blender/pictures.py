"""Renders a model for the README, on the processor only:
blender -b -t 4 --factory-startup --python assets/blender/pictures.py -- magnum"""
import pathlib
import sys

import bpy

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import export_weapons  # noqa: E402

for name in sys.argv[sys.argv.index("--") + 1:]:
    bpy.ops.wm.open_mainfile(filepath=str(HERE / f"{name}.blend"))
    tris, _ = export_weapons.collect()
    export_weapons.preview(name, tris, HERE.parent.parent / "docs" / "models")

"""Reopen generated blend files and validate geometry and packed images."""
import bpy
from pathlib import Path
import json
import math

root = Path(__file__).resolve().parent
for spec in json.loads((root/"assets.json").read_text(encoding="utf-8")):
    f = root/"models"/(spec["key"]+".blend")
    bpy.ops.wm.open_mainfile(filepath=str(f))
    obj = next(o for o in bpy.context.scene.objects if o.type=="MESH")
    assert len(obj.data.polygons)==12 and len(obj.data.uv_layers)==1
    assert all(p.area>0 for p in obj.data.polygons)
    assert any(i.packed_file for i in bpy.data.images)
    expected = (spec["width_m"],spec["thickness_m"],spec["height_m"])
    assert all(math.isclose(a,b,abs_tol=1e-6) for a,b in zip(obj.dimensions,expected))
    print(f.name, "verified reopen", tuple(round(n,6) for n in obj.dimensions))

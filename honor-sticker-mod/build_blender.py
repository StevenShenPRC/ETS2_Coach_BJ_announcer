"""Run with Blender --background --factory-startup --python build_blender.py."""
from pathlib import Path
import json
import bpy
from mathutils import Quaternion

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "models"
OUT.mkdir(exist_ok=True)
assets = json.loads((ROOT / "assets.json").read_text(encoding="utf-8"))


def material(name, color, image=None):
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    mat.diffuse_color = (*color, 1)
    mat.use_backface_culling = True
    nodes = mat.node_tree.nodes
    bsdf = nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = (*color, 1)
    bsdf.inputs["Roughness"].default_value = .85
    if image:
        tex = nodes.new("ShaderNodeTexImage")
        tex.image = image
        tex.extension = "EXTEND"
        tex.location = (-350, 200)
        mat.node_tree.links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    mat["recommended_scs_shader"] = "eut2.dif"
    return mat


for asset in assets:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.length_unit = "METERS"
    image = bpy.data.images.load(str(ROOT / "source" / (asset["source"] + ".png")))
    image.pack()
    image.filepath = "//../source/" + asset["source"] + ".png"
    front = material(asset["key"] + "_face", (.7,.05,.03), image)
    rear = material("paper_back", (.68,.65,.55))
    verts, faces, indices = [], [], []
    for mat, corners, normal in asset["faces"]:
        base = len(verts)
        verts.extend(corners)
        faces.extend(((base,base+1,base+2),(base,base+2,base+3)))
        indices.extend((mat,mat))
    mesh = bpy.data.meshes.new(asset["key"] + "_mesh")
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    assert not mesh.validate(verbose=True)
    obj = bpy.data.objects.new(asset["key"], mesh)
    scene.collection.objects.link(obj)
    obj.data.materials.append(front)
    obj.data.materials.append(rear)
    for poly, index in zip(mesh.polygons, indices):
        poly.material_index = index
        poly.use_smooth = False
        assert poly.area > 0
    uvs = mesh.uv_layers.new(name="UVMap")
    for poly in mesh.polygons:
        for loop_index in poly.loop_indices:
            vi = mesh.loops[loop_index].vertex_index
            uvs.data[loop_index].uv = [(0,0),(1,0),(1,1),(0,1)][vi % 4]
    # SCS vertex-color convention, neutral RGB; preview material does not
    # multiply this value.
    col = mesh.color_attributes.new(name="Col", type="FLOAT_COLOR", domain="CORNER")
    for item in col.data:
        item.color = (.5,.5,.5,1)
    obj["display_name"] = asset["name"]
    obj["width_m"] = asset["width_m"]
    obj["height_m"] = asset["height_m"]
    obj["mount_origin"] = "center; front normal -Y; Z up"
    obj["recommended_scs_part"] = "defaultpart"
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    # Blender front view: +Z vertical, observer at negative Y.
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                space = area.spaces.active
                space.region_3d.view_rotation = Quaternion((.7071068,.7071068,0,0))
                space.region_3d.view_distance = 1.0
                space.region_3d.view_location = (0,0,0)
                space.region_3d.view_perspective = "ORTHO"
                space.shading.type = "MATERIAL"
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT / (asset["key"]+".blend")))
    bpy.ops.export_scene.gltf(filepath=str(OUT / (asset["key"]+".glb")),
                             export_format="GLB", use_selection=True,
                             export_materials="EXPORT", export_yup=True)
    print("Verified mesh", asset["key"], len(mesh.vertices), len(mesh.polygons),
          tuple(round(n,6) for n in obj.dimensions))

"""Build original, generic windshield accessories from approved PSD composites.

Run with Python + Pillow. No vehicle-specific data or game assets required.
"""
from pathlib import Path
import io
import json
import math
import struct
from PIL import Image

ROOT = Path(__file__).resolve().parent
REL = "vehicle/truck/upgrade/bj_honor_sticker"
BASE = ROOT / "scs_source"
MODELS = BASE / REL
TEXTURES = ROOT / "dds"
WIDTH = 0.65
THICKNESS = 0.001
SPECS = (
    ("worker_pioneer", "工人先锋号线路", "Workers_Pioneer_Route"),
    ("quality_service", "优质服务车", "Quality_Service_Vehicle"),
)


def save_dds(image, path):
    """BC1 DDS with complete mip chain; legacy header for SCS compatibility."""
    image = image.convert("RGB")
    levels = []
    level = image
    while True:
        buffer = io.BytesIO()
        level.save(buffer, format="DDS", pixel_format="DXT1")
        binary = buffer.getvalue()
        expected = max(1, (level.width + 3) // 4) * max(1, (level.height + 3) // 4) * 8
        assert len(binary) == 128 + expected
        levels.append((binary[:128], binary[128:]))
        if level.size == (1, 1):
            break
        level = level.resize((max(1, level.width // 2), max(1, level.height // 2)),
                             Image.Resampling.LANCZOS)
    header = bytearray(levels[0][0])
    flags = struct.unpack_from("<I", header, 8)[0] | 0x20000
    struct.pack_into("<I", header, 8, flags)
    struct.pack_into("<I", header, 20, len(levels[0][1]))
    struct.pack_into("<I", header, 28, len(levels))
    struct.pack_into("<I", header, 108, 0x401008)  # TEXTURE|COMPLEX|MIPMAP
    path.write_bytes(header + b"".join(data for _, data in levels))
    with Image.open(path) as check:
        check.load()
        assert check.size == image.size
    return len(levels)


def texture(image, key):
    image.save(MODELS / (key + ".tga"))
    (MODELS / (key + ".tobj")).write_text(
        f"map 2d {key}.tga\naddr clamp_to_edge clamp_to_edge\n", encoding="ascii")
    return save_dds(image, TEXTURES / (key + ".dds"))


def geometry(w, h):
    """Original generic sheet; Blender X horizontal, Z up, front toward -Y.

    Separate vertices at creases keep front, rear and edge normals flat.
    """
    x, y, z = w / 2, THICKNESS / 2, h / 2
    a, b, c, d = [(-x,-y,-z),(x,-y,-z),(x,-y,z),(-x,-y,z)]
    e, f, g, j = [(-x,y,-z),(x,y,-z),(x,y,z),(-x,y,z)]
    return [
        (0, (a,b,c,d), (0,-1,0)),
        (1, (f,e,j,g), (0,1,0)),
        (1, (e,a,d,j), (-1,0,0)),
        (1, (b,f,g,c), (1,0,0)),
        (1, (e,f,b,a), (0,0,-1)),
        (1, (d,c,g,j), (0,0,1)),
    ]


def scs_coord(p):
    return p[0], p[2], -p[1]


def floats(p):
    return " ".join("&" + struct.pack(">f", val).hex() for val in p)


def stream(fmt, tag, values, aliases=False):
    fields = [f"    Stream {{\n        Format: {fmt}\n        Tag: \"{tag}\""]
    if aliases:
        fields.append('        AliasCount: 1\n        Aliases: "tex_coord_0"')
    fields.extend(f"        {i} ( {floats(v)} )" for i,v in enumerate(values))
    fields.append("    }")
    return "\n".join(fields)


def make_pim(key, faces):
    """PIM v5 textual intermediate; conversion tool validation pending."""
    aliases = ("sticker_face", "paper_back")
    result = [f'''Header {{
    FormatVersion: 5
    Source: "BJ Honor Sticker generator"
    Type: "Model"
    Name: "{key}"
}}
Global {{
    VertexCount: 24
    TriangleCount: 12
    MaterialCount: 2
    PieceCount: 2
    PartCount: 1
    BoneCount: 0
    LocatorCount: 0
    Skeleton: "{key}.pis"
}}''']
    for alias in aliases:
        result.append(f'Material {{\n    Alias: "{alias}"\n    Effect: "eut2.dif"\n}}')
    for mat in range(2):
        vertices, normals, uv, tris = [], [], [], []
        for material, corners, normal in faces:
            if material != mat:
                continue
            offset = len(vertices)
            vertices.extend(map(scs_coord, corners))
            normals.extend([scs_coord(normal)]*4)
            # DirectX texture origin is upper-left.
            uv.extend([(0,1),(1,1),(1,0),(0,0)])
            tris.extend([(offset+2,offset+1,offset),
                         (offset+3,offset+2,offset)])
        result.append(f'''Piece {{
    Index: {mat}
    Material: {mat}
    VertexCount: {len(vertices)}
    TriangleCount: {len(tris)}
    StreamCount: 4''')
        result.extend((stream("FLOAT3","_POSITION",vertices),
                       stream("FLOAT3","_NORMAL",normals),
                       stream("FLOAT4","_RGBA",[(.5,.5,.5,1)]*len(vertices)),
                       stream("FLOAT2","_UV0",uv,True)))
        result.append("    Triangles {")
        result.extend(f"        {i} ( {' '.join(map(str,t))} )" for i,t in enumerate(tris))
        result.append("    }\n}")
    result.append('Part {\n    Name: "defaultpart"\n    PieceCount: 2\n    LocatorCount: 0\n    Pieces: 0 1\n    Locators:\n}')
    (MODELS/(key+".pim")).write_text("\n".join(result)+"\n", encoding="ascii")


def make_pit(key):
    def material(alias, texture_name):
        attrs = [
            ("FLOAT3","diffuse","1.0 1.0 1.0"),
            ("FLOAT3","specular","0.0 0.0 0.0"),
            ("FLOAT","shininess","5.0"),
            ("FLOAT","add_ambient","0.0"),
            ("FLOAT","reflection","0.0"),
        ]
        body = [f'    Material {{\n        Alias: "{alias}"\n        Effect: "eut2.dif"\n        Flags: 0\n        AttributeCount: 5\n        TextureCount: 1']
        for fmt, tag, value in attrs:
            body.append(f'        Attribute {{\n            Format: {fmt}\n            Tag: "{tag}"\n            Value: ( {value} )\n        }}')
        body.append(f'        Texture {{\n            Tag: "texture[0]:texture_base"\n            Value: "/{REL}/{texture_name}"\n        }}\n    }}')
        return "\n".join(body)
    data = f'''Header {{
    FormatVersion: 1
    Source: "BJ Honor Sticker generator"
    Type: "Trait"
    Name: "{key}"
}}
Global {{
    LookCount: 1
    VariantCount: 1
    PartCount: 1
    MaterialCount: 2
}}
Look {{
    Name: "default"
{material("sticker_face", key)}
{material("paper_back", "paper_back")}
}}
Variant {{
    Name: "default"
    Part {{
        Name: "defaultpart"
        AttributeCount: 1
        Attribute {{
            Format: INT
            Tag: "visible"
            Value: ( 1 )
        }}
    }}
}}
'''
    (MODELS/(key+".pit")).write_text(data,encoding="ascii")


def main():
    MODELS.mkdir(parents=True,exist_ok=True)
    TEXTURES.mkdir(exist_ok=True)
    texture(Image.new("RGB",(16,16),(215,210,196)), "paper_back")
    assets = []
    for key, name, source in SPECS:
        with Image.open(ROOT/"source"/(source+".psd")) as psd:
            img = psd.convert("RGBA")
            # The edited PSDs contain a few partially transparent edge pixels.
            # Keep their original RGBA master; export a fully opaque paper texture.
            assert img.getchannel("A").getextrema()[0] > 0, "Unexpected cutout"
            w,h = img.size
            img.save(ROOT/"source"/(source+".png"))
            # Resampling into a power-of-two texture does not change the mesh's
            # original physical aspect ratio; the UV mapping restores it.
            game_tex = img.convert("RGB").resize((2048,512), Image.Resampling.LANCZOS)
        mip_count = texture(game_tex,key)
        height = WIDTH*h/w
        faces = geometry(WIDTH,height)
        make_pim(key,faces)
        make_pit(key)
        for mat, verts, normal in faces:
            p,q,r = verts[:3]
            a = [q[i]-p[i] for i in range(3)]
            b = [r[i]-p[i] for i in range(3)]
            cross = (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
            assert sum(cross[i]*normal[i] for i in range(3)) > 0, "Invalid face normal"
        assets.append(dict(key=key,name=name,source=source,source_size=[w,h],
                           texture_size=[2048,512],width_m=WIDTH,height_m=height,
                           thickness_m=THICKNESS,triangles=12,mips=mip_count,
                           faces=faces))
        print(f"{key}: {w}x{h}, {WIDTH:.3f} x {height:.3f} m, {mip_count} mip levels")
    (ROOT/"assets.json").write_text(json.dumps(assets,ensure_ascii=False,indent=2),encoding="utf-8")


if __name__ == "__main__":
    main()

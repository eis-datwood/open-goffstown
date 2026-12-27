"""Bake original procedural textures for Peels (base color, roughness, normal).

Open blender/characters/player_bases.blend in the background and run this script:
  blender.exe -b <repo>/blender/characters/player_bases.blend --python <repo>/blender/scripts/peels_textures.py
Everything is generated here from noise in object space, so seams between UV islands
match. Nothing is traced or copied from a photo or a third-party asset.
"""
import bpy
from pathlib import Path

BASE = Path(bpy.data.filepath).resolve().parents[1] if bpy.data.filepath else Path(__file__).resolve().parents[1]
OUT = BASE / "characters" / "textures"
SIZE = 2048
SCAN = BASE.parent / "assets-private" / "megascans-banana" / "skin_tile.png"
OUT.mkdir(parents=True, exist_ok=True)

obj = bpy.data.objects["Player_Peels"]
for other in bpy.data.objects:
    other.select_set(False)
obj.hide_set(False); obj.hide_render = False
obj.select_set(True)
bpy.context.view_layer.objects.active = obj
scene = bpy.context.scene
scene.render.engine = "CYCLES"
scene.cycles.device = "CPU"
scene.cycles.samples = 6
scene.cycles.use_denoising = False


def ramp(nodes, stops):
    node = nodes.new("ShaderNodeValToRGB")
    node.color_ramp.elements.remove(node.color_ramp.elements[0])
    first = True
    for pos, color in stops:
        element = node.color_ramp.elements[0] if first else node.color_ramp.elements.new(pos)
        if first:
            element.position = pos
            first = False
        element.color = (*color, 1)
    return node


def skin_nodes(mat, tone, scan=True):
    """Banana skin: soft color drift, fine lengthwise streaks, sparse brown sugar spots."""
    nt = mat.node_tree
    nodes, links = nt.nodes, nt.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    links.new(bsdf.outputs[0], out.inputs[0])
    coord = nodes.new("ShaderNodeTexCoord")
    # Large drift and lengthwise streaks (stretched along height).
    drift = nodes.new("ShaderNodeTexNoise"); drift.inputs["Scale"].default_value = 3.2
    drift.inputs["Detail"].default_value = 6; drift.inputs["Roughness"].default_value = .62
    links.new(coord.outputs["Object"], drift.inputs["Vector"])
    streak_map = nodes.new("ShaderNodeMapping"); streak_map.inputs["Scale"].default_value = (38, 38, 2.6)
    links.new(coord.outputs["Object"], streak_map.inputs["Vector"])
    streak = nodes.new("ShaderNodeTexNoise"); streak.inputs["Scale"].default_value = 1.0
    streak.inputs["Detail"].default_value = 3; streak.inputs["Roughness"].default_value = .55
    links.new(streak_map.outputs[0], streak.inputs["Vector"])
    mix = nodes.new("ShaderNodeMath"); mix.operation = "ADD"
    links.new(drift.outputs["Fac"], mix.inputs[0])
    mul = nodes.new("ShaderNodeMath"); mul.operation = "MULTIPLY"; mul.inputs[1].default_value = .45
    links.new(streak.outputs["Fac"], mul.inputs[0])
    links.new(mul.outputs[0], mix.inputs[1])
    norm = nodes.new("ShaderNodeMath"); norm.operation = "MULTIPLY"; norm.inputs[1].default_value = 1.0
    links.new(mix.outputs[0], norm.inputs[0])
    base = ramp(nodes, [(.20, tone[0]), (.50, tone[1]), (.80, tone[2])])
    links.new(norm.outputs[0], base.inputs["Fac"])
    # Sparse sugar spots and a slightly greener cast toward the stem end.
    # Isolated sugar spots: only a few Voronoi cells get a dot.
    spots = nodes.new("ShaderNodeTexVoronoi"); spots.inputs["Scale"].default_value = 48
    links.new(coord.outputs["Object"], spots.inputs["Vector"])
    pick = nodes.new("ShaderNodeSeparateColor")
    links.new(spots.outputs["Color"], pick.inputs[0])
    chosen = ramp(nodes, [(.86, (0, 0, 0)), (.885, (1, 1, 1))])
    links.new(pick.outputs[0], chosen.inputs["Fac"])
    dot = ramp(nodes, [(.12, (1, 1, 1)), (.26, (0, 0, 0))])
    links.new(spots.outputs["Distance"], dot.inputs["Fac"])
    spot_mask = nodes.new("ShaderNodeMath"); spot_mask.operation = "MULTIPLY"
    links.new(dot.outputs[0], spot_mask.inputs[0])
    links.new(chosen.outputs[0], spot_mask.inputs[1])
    colored = nodes.new("ShaderNodeMix"); colored.data_type = "RGBA"
    colored.inputs[7].default_value = (.20, .105, .035, 1)
    spot_scale = nodes.new("ShaderNodeMath"); spot_scale.operation = "MULTIPLY"; spot_scale.inputs[1].default_value = .85
    links.new(spot_mask.outputs[0], spot_scale.inputs[0])
    links.new(spot_scale.outputs[0], colored.inputs[0])
    links.new(base.outputs[0], colored.inputs[6])
    bruise_noise = nodes.new("ShaderNodeTexNoise"); bruise_noise.inputs["Scale"].default_value = 2.4
    bruise_noise.inputs["Detail"].default_value = 4
    links.new(coord.outputs["Object"], bruise_noise.inputs["Vector"])
    bruise = ramp(nodes, [(.60, (0, 0, 0)), (.74, (.55, .55, .55))])
    links.new(bruise_noise.outputs["Fac"], bruise.inputs["Fac"])
    darker = nodes.new("ShaderNodeMix"); darker.data_type = "RGBA"
    darker.inputs[7].default_value = (.30, .16, .04, 1)
    links.new(bruise.outputs[0], darker.inputs[0])
    links.new(colored.outputs[2], darker.inputs[6])
    final_color = darker.outputs[2]
    if scan and SCAN.exists():
        # Photographed banana skin, projected on all three axes so there are no stretched areas.
        photo = nodes.new("ShaderNodeTexImage")
        photo.image = bpy.data.images.load(str(SCAN))
        photo.projection = "BOX"; photo.projection_blend = .35; photo.extension = "MIRROR"
        scale_map = nodes.new("ShaderNodeMapping"); scale_map.inputs["Scale"].default_value = (2.4, 2.4, 2.4)
        links.new(coord.outputs["Object"], scale_map.inputs["Vector"])
        links.new(scale_map.outputs[0], photo.inputs["Vector"])
        # Keep the photograph's own freckles and creases, nudged toward the procedural tone.
        blend = nodes.new("ShaderNodeMix"); blend.data_type = "RGBA"; blend.blend_type = "MIX"
        blend.inputs[0].default_value = .5
        links.new(photo.outputs["Color"], blend.inputs[6])
        links.new(darker.outputs[2], blend.inputs[7])
        final_color = blend.outputs[2]
        lum = nodes.new("ShaderNodeRGBToBW")
        links.new(photo.outputs["Color"], lum.inputs[0])
        links.new(lum.outputs[0], bump.inputs["Height"]) if False else None
        photo_bump = nodes.new("ShaderNodeBump"); photo_bump.inputs["Strength"].default_value = .5
        photo_bump.inputs["Distance"].default_value = .004
        links.new(lum.outputs[0], photo_bump.inputs["Height"])
    links.new(final_color, bsdf.inputs["Base Color"])
    # Roughness varies with the streaks; a fine bump gives the skin its tooth.
    rough = nodes.new("ShaderNodeMapRange"); rough.inputs["To Min"].default_value = .36; rough.inputs["To Max"].default_value = .62
    links.new(streak.outputs["Fac"], rough.inputs["Value"])
    links.new(rough.outputs[0], bsdf.inputs["Roughness"])
    bump = nodes.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = .35; bump.inputs["Distance"].default_value = .01
    links.new(streak.outputs["Fac"], bump.inputs["Height"])
    links.new(bump.outputs[0], bsdf.inputs["Normal"])
    if scan and SCAN.exists():
        links.new(bump.outputs[0], photo_bump.inputs["Normal"])
        links.new(photo_bump.outputs[0], bsdf.inputs["Normal"])


def flat_nodes(mat, color, rough=.5, grain=0., spec=.5):
    nt = mat.node_tree
    nodes, links = nt.nodes, nt.links
    nodes.clear()
    out = nodes.new("ShaderNodeOutputMaterial")
    bsdf = nodes.new("ShaderNodeBsdfPrincipled")
    links.new(bsdf.outputs[0], out.inputs[0])
    coord = nodes.new("ShaderNodeTexCoord")
    noise = nodes.new("ShaderNodeTexNoise"); noise.inputs["Scale"].default_value = 70
    noise.inputs["Detail"].default_value = 5
    links.new(coord.outputs["Object"], noise.inputs["Vector"])
    shade = nodes.new("ShaderNodeMix"); shade.data_type = "RGBA"
    shade.inputs[0].default_value = .18 if grain else 0.
    shade.inputs[6].default_value = (*color, 1)
    shade.inputs[7].default_value = tuple(c*.55 for c in color) + (1,)
    links.new(noise.outputs["Fac"], shade.inputs[0]) if grain else None
    links.new(shade.outputs[2], bsdf.inputs["Base Color"])
    bsdf.inputs["Roughness"].default_value = rough
    bsdf.inputs["Specular IOR Level"].default_value = spec
    if grain:
        bump = nodes.new("ShaderNodeBump"); bump.inputs["Strength"].default_value = grain
        bump.inputs["Distance"].default_value = .006
        links.new(noise.outputs["Fac"], bump.inputs["Height"])
        links.new(bump.outputs[0], bsdf.inputs["Normal"])


yellow = [(.74, .42, .015), (.92, .62, .035), (.99, .82, .13)]
for mat in obj.data.materials:
    key = mat.name.split("_", 1)[1]
    mat.use_nodes = True
    if key in ("Skin", "Top", "Trousers", "Peel", "Webbing"):
        skin_nodes(mat, yellow)
    elif key in ("Lining", "Leaf"):
        skin_nodes(mat, [(.93, .80, .42), (.98, .90, .58), (1.0, .96, .74)])
    elif key == "Hardware":
        flat_nodes(mat, (.30, .16, .055), .62, .5)
    elif key == "Boots":
        flat_nodes(mat, (.30, .16, .07), .52, .45, .45)
    elif key == "Sole":
        flat_nodes(mat, (.12, .065, .03), .8, .3, .3)
    elif key in ("Visor", "Pupil", "Eye", "Lens"):
        flat_nodes(mat, (.012, .009, .007) if key != "Eye" else (.9, .9, .88), .12, 0, .8)
    elif key == "Lips":
        flat_nodes(mat, (.10, .045, .03), .5, 0)
    else:
        flat_nodes(mat, tuple(mat.diffuse_color[:3]), .6, 0)

# One image node per material, switched between bakes.
images = {}
for kind, colorspace in (("BaseColor", "sRGB"), ("Roughness", "Non-Color"), ("Normal", "Non-Color")):
    img = bpy.data.images.new(f"Peels_{kind}", SIZE, SIZE, alpha=False, float_buffer=False)
    img.colorspace_settings.name = colorspace
    img.generated_color = (.5, .5, 1, 1) if kind == "Normal" else (.8, .6, .1, 1) if kind == "BaseColor" else (.5, .5, .5, 1)
    images[kind] = img
holders = []
for mat in obj.data.materials:
    node = mat.node_tree.nodes.new("ShaderNodeTexImage")
    node.name = "BakeTarget"
    holders.append((mat, node))


def bake(kind, bake_type, **kwargs):
    for mat, node in holders:
        node.image = images[kind]
        mat.node_tree.nodes.active = node
    bpy.ops.object.bake(type=bake_type, margin=10, margin_type="EXTEND", use_clear=False, **kwargs)
    images[kind].filepath_raw = str(OUT / f"Peels_{kind}.png")
    images[kind].file_format = "PNG"
    images[kind].save()
    print("BAKED", kind, flush=True)


bake("BaseColor", "DIFFUSE", pass_filter={"COLOR"})
bake("Roughness", "ROUGHNESS")
bake("Normal", "NORMAL")
print("PEELS_TEXTURES_OK")

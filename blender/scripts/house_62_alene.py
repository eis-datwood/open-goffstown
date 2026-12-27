"""Run: blender -b --factory-startup -P blender/scripts/house_62_alene.py

Builds 62 Alene Lane (hollow shell, garage, basement, first floor) into blender/houses/62-alene-lane/house.blend.
Meters, front faces -Y, origin on the ground at the center of the combined
footprint. Dimensions follow the assessor's physical record (see docs/plan.md);
heights, window positions and the garage wing are read from private reference
photos and are approximate. Everything here is deterministic.
"""
import bpy
import bmesh
import json
from math import radians, atan2
from pathlib import Path
from tempfile import TemporaryDirectory
from contextlib import chdir

root = Path(__file__).resolve().parents[1]
out = root/'houses/62-alene-lane'
out.mkdir(parents=True, exist_ok=True)
FT = 0.3048

# Linear RGB. Names match the shared Unreal materials; colors come from the look table.
PALETTE = {
    'M_Siding_Vinyl': (0.72, 0.70, 0.64),
    'M_Trim_Painted': (0.80, 0.80, 0.78),
    'M_Roof_Shingle': (0.035, 0.035, 0.04),
    'M_Window_Glass': (0.12, 0.17, 0.22),
    'M_Shutter_Painted': (0.025, 0.03, 0.045),
    'M_Door_Painted': (0.03, 0.045, 0.07),
    'M_Garage_Door': (0.75, 0.75, 0.72),
    'M_Garage_Groove': (0.35, 0.35, 0.34),
    'M_Deck_Painted': (0.22, 0.23, 0.25),
    'M_Foundation_Concrete': (0.30, 0.30, 0.29),
    'M_Granite': (0.28, 0.29, 0.30),
    'M_Wall_Interior': (0.62, 0.56, 0.42),
    'M_Ceiling_Painted': (0.80, 0.78, 0.72),
    'M_Floor_Hardwood': (0.05, 0.02, 0.012),
    'M_Floor_Carpet': (0.42, 0.38, 0.33),
    'M_Floor_Tile': (0.75, 0.75, 0.73),
    'M_Floor_Concrete': (0.28, 0.28, 0.27),
    'M_Joist_Wood': (0.36, 0.22, 0.10),
    'M_Cabinet_Painted': (0.30, 0.32, 0.31),
    'M_Counter': (0.72, 0.72, 0.70),
    'M_Appliance_Steel': (0.38, 0.38, 0.40),
    'M_Appliance_White': (0.80, 0.80, 0.80),
    'M_Fireplace_White': (0.82, 0.82, 0.80),
}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 1.0
coll = bpy.data.collections.new('House_62_Alene')
scene.collection.children.link(coll)

mats = {}
for name, (r, g, b) in PALETTE.items():
    m = bpy.data.materials.new(name)
    m.diffuse_color = (r, g, b, 1)
    m.use_nodes = True
    m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (r, g, b, 1)
    m.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = 0.7
    if name == 'M_Siding_Vinyl':
        # Preview of the shared Unreal material: 1 UV unit is 1 m, one course every 0.1 m.
        nt = m.node_tree
        bsdf = nt.nodes['Principled BSDF']
        uv = nt.nodes.new('ShaderNodeTexCoord')
        wave = nt.nodes.new('ShaderNodeTexWave')
        wave.wave_type, wave.bands_direction, wave.wave_profile = 'BANDS', 'Y', 'SAW'
        wave.inputs['Scale'].default_value = 10.0 / 6.2831853
        wave.inputs['Distortion'].default_value = 0.0
        wave.inputs['Detail'].default_value = 0.0
        ramp = nt.nodes.new('ShaderNodeValToRGB')
        ramp.color_ramp.elements[0].color = (0.55, 0.55, 0.55, 1)
        ramp.color_ramp.elements[1].color = (1.0, 1.0, 1.0, 1)
        mix = nt.nodes.new('ShaderNodeMixRGB')
        mix.blend_type, mix.inputs['Fac'].default_value = 'MULTIPLY', 1.0
        mix.inputs['Color1'].default_value = (r, g, b, 1)
        bump = nt.nodes.new('ShaderNodeBump')
        bump.inputs['Strength'].default_value, bump.inputs['Distance'].default_value = 0.8, 0.02
        nt.links.new(uv.outputs['UV'], wave.inputs['Vector'])
        nt.links.new(wave.outputs['Fac'], ramp.inputs['Fac'])
        nt.links.new(ramp.outputs['Color'], mix.inputs['Color2'])
        nt.links.new(mix.outputs['Color'], bsdf.inputs['Base Color'])
        nt.links.new(wave.outputs['Fac'], bump.inputs['Height'])
        nt.links.new(bump.outputs['Normal'], bsdf.inputs['Normal'])
    mats[name] = m


class Mesh:
    """Collect boxes and prisms with a material per piece, then make one object."""
    def __init__(self, name):
        self.name = name
        self.bm = bmesh.new()
        self.slots = []

    def slot(self, mat):
        if mat not in self.slots:
            self.slots.append(mat)
        return self.slots.index(mat)

    def _faces(self, verts, faces, mat):
        i = self.slot(mat)
        vs = [self.bm.verts.new(v) for v in verts]
        for f in faces:
            face = self.bm.faces.new([vs[k] for k in f])
            face.material_index = i

    def box(self, x0, x1, y0, y1, z0, z1, mat):
        v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
             (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        f = [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        self._faces(v, f, mat)

    def box_m(self, x0, x1, y0, y1, z0, z1, mat_bottom, mat_top, mat_side):
        v = [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0),
             (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
        vs = [self.bm.verts.new(c) for c in v]
        faces = [((0, 3, 2, 1), mat_bottom), ((4, 5, 6, 7), mat_top), ((0, 1, 5, 4), mat_side),
                 ((1, 2, 6, 5), mat_side), ((2, 3, 7, 6), mat_side), ((3, 0, 4, 7), mat_side)]
        for idx, mat in faces:
            face = self.bm.faces.new([vs[k] for k in idx])
            face.material_index = self.slot(mat)

    def prism_x(self, x0, x1, profile, mat):
        """Extrude a closed (y, z) profile along X. Profile is counter clockwise seen from +X."""
        n = len(profile)
        v = [(x0, y, z) for y, z in profile] + [(x1, y, z) for y, z in profile]
        f = [tuple(reversed(range(n))), tuple(range(n, 2 * n))]
        for k in range(n):
            f.append((k, (k + 1) % n, n + (k + 1) % n, n + k))
        self._faces(v, f, mat)

    def prism_y(self, y0, y1, profile, mat):
        """Extrude a closed (x, z) profile along Y."""
        n = len(profile)
        v = [(x, y0, z) for x, z in profile] + [(x, y1, z) for x, z in profile]
        f = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))]
        for k in range(n):
            f.append((k, n + k, n + (k + 1) % n, (k + 1) % n))
        self._faces(v, f, mat)

    def build(self, location=(0, 0, 0), rotation_z=0.0):
        bmesh.ops.recalc_face_normals(self.bm, faces=self.bm.faces)
        me = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(me)
        self.bm.free()
        for m in self.slots:
            me.materials.append(mats[m])
        me.uv_layers.new(name='UVMap')
        obj = bpy.data.objects.new(self.name, me)
        obj.location = location
        obj.rotation_euler = (0, 0, radians(rotation_z))
        coll.objects.link(obj)
        return obj


def roof_slabs(m, x0, x1, ycen, half, z_eave, rise, ov, th, mat):
    """Two thin roof planes of a gable along X. ov is the overhang, th the thickness."""
    slope = rise / half
    ye = half + ov
    zl = z_eave - ov * slope
    for s in (-1, 1):
        y_out, y_in = ycen + s * ye, ycen
        z_out, z_in = zl, z_eave + rise
        # top surface and underside, closed slab
        prof = [(y_out, z_out), (y_in, z_in), (y_in, z_in - th), (y_out, z_out - th)]
        if s > 0:
            prof = list(reversed(prof))
        m.prism_x(x0 - ov, x1 + ov, prof, mat)


OPEN = []     # wall openings to cut: (x0, x1, height, loc, rot, arch_radius)
T = 0.20      # exterior wall thickness
P = 0.12      # partition thickness
INSET = 0.07


def window(name, w, h, loc, rot, shutters=True, arch=False, vmull=False, half=False):
    """Frame ring and glass in a wall opening. Local X is along the wall, local -Y is outward."""
    from math import cos, sin, pi
    m = Mesh(name)
    y0, y1 = -0.06, 0.12
    i = INSET
    m.box(-w / 2, -w / 2 + i, y0, y1, 0, h, 'M_Trim_Painted')
    m.box(w / 2 - i, w / 2, y0, y1, 0, h, 'M_Trim_Painted')
    m.box(-w / 2 + i, w / 2 - i, y0, y1, 0, i, 'M_Trim_Painted')
    m.box(-w / 2 + i, w / 2 - i, y0, y1, h - i, h, 'M_Trim_Painted') if not arch else None
    m.box((0.0 if half else -w / 2 + i), w / 2 - i, 0.04, 0.06, i, h - i, 'M_Window_Glass')   # half: the other half is a sliding leaf
    if vmull:
        m.box(-0.02, 0.02, 0.0, 0.10, i, h - i, 'M_Trim_Painted')
    elif not (arch and h < 0.5):
        m.box(-w / 2 + i, w / 2 - i, 0.0, 0.10, h / 2 - 0.015, h / 2 + 0.015, 'M_Trim_Painted')
    r = w / 2 if arch else 0.0
    if arch:
        n = 16
        outer = [(r * cos(pi * k / n), h + r * sin(pi * k / n)) for k in range(n + 1)]
        inner = [((r - i) * cos(pi * k / n), h + (r - i) * sin(pi * k / n)) for k in range(n + 1)]
        m.prism_y(y0, y1, outer + inner[::-1], 'M_Trim_Painted')
        m.box(-r + i, r - i, y0, y1, h - i, h, 'M_Trim_Painted')
        gp = [((r - i) * cos(pi * k / n), h + (r - i) * sin(pi * k / n)) for k in range(n + 1)]
        m.prism_y(0.04, 0.06, [(x, z) for x, z in reversed(gp)], 'M_Window_Glass')
    if shutters:
        sw = 0.40
        for s_ in (-1, 1):
            xa = s_ * (w / 2 + 0.03 + sw / 2)
            m.box(xa - sw / 2, xa + sw / 2, -0.06, -0.015, 0.02, h - 0.02, 'M_Shutter_Painted')
    OPEN.append((-w / 2 + i, w / 2 - i, h - i, loc, rot, (r - i) if arch else 0.0, i))
    return m.build(loc, rot)


def door(name, w, h, loc, rot, mat, hinge_left=True, interior=False):
    """Origin on the hinge edge at the bottom so the game can swing it."""
    m = Mesh(name)
    x0, x1 = (0, w) if hinge_left else (-w, 0)
    if interior:
        m.box(x0, x1, -0.02, 0.02, 0, h, mat)
    else:
        m.box(x0, x1, 0.06, 0.10, 0, h, mat)
        OPEN.append((x0, x1, h, loc, rot, 0.0, 0.0))
    if mat == 'M_Garage_Door':
        # four sections, the top one with two groups of four small panes
        for k in range(1, 4):
            m.box(x0, x1, 0.052, 0.062, h * k / 4 - 0.008, h * k / 4 + 0.008, 'M_Garage_Groove')
        top0, top1 = h - 0.36, h - 0.05
        for g in (0.27, 0.73):
            gw = (x1 - x0) * 0.42
            gx = x0 + (x1 - x0) * g - gw / 2
            for p_ in range(4):
                pw = gw / 4
                m.box(gx + p_ * pw + 0.02, gx + (p_ + 1) * pw - 0.02, 0.050, 0.062, top0, top1, 'M_Window_Glass')
    return m.build(loc, rot)


# --- dimensions ---------------------------------------------------------------
MAIN_W, MAIN_D = 34 * FT, 26 * FT           # 10.36 x 7.92: first floor 24 deep, the upper floor overhangs the rear by 2
WING_W, WING_D = 14 * FT, 22 * FT           # 4.27 x 6.71
PORCH_D = 5 * FT
DECK = 12 * FT
TOTAL_W = MAIN_W + WING_W
XM0, XM1 = -TOTAL_W / 2 + WING_W, TOTAL_W / 2   # main block span
XW0, XW1 = -TOTAL_W / 2, XM0                    # wing span
HD = MAIN_D / 2
FY = -12 * FT                                    # front wall plane (the door threshold sits here, so it never moves)
BY = FY + MAIN_D                                 # back wall plane (upper floor)
YC_MAIN = (FY + BY) / 2
BY_LOW = BY - 2 * FT                             # ground floor sits back 2 ft
Z_FOUND = 0.60
Z_FLOOR2 = 3.30
Z_EAVE = 5.80
Z_CEIL = 3.00                                    # first floor ceiling; the floor system sits between this and Z_FLOOR2
RISE_MAIN = HD * 0.5                             # 6:12
Z_WING_EAVE = 3.05
REAR_GRADE = -1.0                                # assumed rear ground under the deck, below z=0 (check against the terrain)
GARAGE_DROP = 2.30                               # garage floor below the GIS terrain at the house (estimate, check in Unreal)
WING_HD = WING_D / 2
WING_FY = FY + 2 * FT                            # property card sketch: the wing front sits 2 ft behind the main front
WING_YC = WING_FY + WING_HD                      # its rear lines up with the main first floor rear
RISE_WING = WING_HD * 0.5
objs = []

RT = 0.108   # wall tops sit just under the roof slab so the siding never shows through the shingles

# --- main walls ---------------------------------------------------------------
m = Mesh('Walls_Main')
m.prism_x(XM0, XM1, [(FY, Z_FOUND), (BY_LOW, Z_FOUND), (BY_LOW, Z_FLOOR2), (BY, Z_FLOOR2), (BY, Z_EAVE - RT),
                     (YC_MAIN, Z_EAVE + RISE_MAIN - RT), (FY, Z_EAVE - RT)], 'M_Siding_Vinyl')
objs.append(m.build())

m = Mesh('Foundation_Main')
m.box(XM0 - 0.01, XM1 + 0.01, FY - 0.01, BY_LOW + 0.01, -GARAGE_DROP, Z_FOUND, 'M_Foundation_Concrete')
objs.append(m.build())
m = Mesh('Site_Excavation_Basement')
m.box(XM0, XM1, FY, BY_LOW, -GARAGE_DROP - 0.15, 0.0, 'M_Foundation_Concrete')
exc_b = m.build()
exc_b.display_type = 'WIRE'
exc_b.hide_render = True
objs.append(exc_b)

m = Mesh('Roof_Main')
roof_slabs(m, XM0, XM1, YC_MAIN, HD, Z_EAVE, RISE_MAIN, 0.30, 0.10, 'M_Roof_Shingle')
objs.append(m.build())

# fascia and gable trim in white
m = Mesh('Trim_Main')
m.box(XM0 - 0.30, XM1 + 0.30, FY - 0.30, FY - 0.25, Z_EAVE - 0.18, Z_EAVE, 'M_Trim_Painted')
for xe, sgn in ((XM0, -1), (XM1, 1)):
    for ye in (FY, BY):
        m.box(xe - 0.02 if sgn < 0 else xe - 0.10, xe + 0.10 if sgn < 0 else xe + 0.02,
              ye - 0.02, ye + 0.10, Z_FLOOR2, Z_EAVE, 'M_Trim_Painted')
objs.append(m.build())

# --- garage wing --------------------------------------------------------------
m = Mesh('Walls_Wing')
m.prism_x(XW0, XW1, [(WING_YC - WING_HD, -GARAGE_DROP), (WING_YC + WING_HD, -GARAGE_DROP),
                     (WING_YC + WING_HD, Z_WING_EAVE - RT), (WING_YC, Z_WING_EAVE + RISE_WING - RT),
                     (WING_YC - WING_HD, Z_WING_EAVE - RT)], 'M_Siding_Vinyl')
objs.append(m.build())
m = Mesh('Roof_Wing')
roof_slabs(m, XW0, XW1, WING_YC, WING_HD, Z_WING_EAVE, RISE_WING, 0.25, 0.10, 'M_Roof_Shingle')
objs.append(m.build())
m = Mesh('Foundation_Wing_Front')
m.box(XW0, XM0, WING_FY - 0.03, WING_FY, -GARAGE_DROP, -0.05, 'M_Foundation_Concrete')
objs.append(m.build())
m = Mesh('Foundation_Wing')
m.box(XW0 - 0.01, XW1, WING_YC - WING_HD - 0.01, WING_YC + WING_HD + 0.01, -GARAGE_DROP, -GARAGE_DROP + 0.40, 'M_Foundation_Concrete')
objs.append(m.build())
# Hint for the game: this volume must be open ground (Landscape hole or lowered terrain).
# It covers the wing footprint plus a 3 m apron on the driveway side. Not rendered, not exported as a mesh.
m = Mesh('Site_Excavation_Garage')
m.box(XW0 - 3.0, XW1, WING_YC - WING_HD, WING_YC + WING_HD, -GARAGE_DROP - 0.15, 0.0, 'M_Foundation_Concrete')
exc = m.build()
exc.display_type = 'WIRE'
exc.hide_render = True
objs.append(exc)

# chimney stands on the rear wall plane over the wing, about 0.8 m west of the main block
m = Mesh('Chimney')
cx0, cx1 = XM0 - 2.2, XM0 - 0.8
z_top = Z_EAVE + 1.2
m.box(cx0, cx1, BY_LOW - 0.02, BY_LOW + 0.60, 0.0, z_top, 'M_Siding_Vinyl')
m.box(cx0 + 0.15, cx1 - 0.15, BY_LOW + 0.10, BY_LOW + 0.50, z_top, z_top + 0.10, 'M_Trim_Painted')
objs.append(m.build())

# --- front porch --------------------------------------------------------------
door_x = (XM0 + XM1) / 2
PX0, PX1 = XM0, XM1                              # property card: 34 ft, exactly the width of the main block
PY0 = FY - PORCH_D
PORCH_BASE = -1.0                                # buried: the porch footing runs below any ground the game puts there
m = Mesh('Porch_Deck')
m.box(PX0, PX1, PY0, FY, 0.42, 0.60, 'M_Deck_Painted')
# a thin fascia board under the deck edge, open underneath; the posts carry the load down to the ground
m.box(PX0, PX1, PY0, PY0 + 0.04, 0.30, 0.42, 'M_Deck_Painted')
m.box(PX0, PX0 + 0.04, PY0, FY, 0.30, 0.42, 'M_Deck_Painted')
m.box(PX1 - 0.04, PX1, PY0, FY, 0.30, 0.42, 'M_Deck_Painted')
for px in (PX0 + 0.20, door_x - 2.2, door_x + 2.2, PX1 - 0.20):
    m.box(px - 0.07, px + 0.07, PY0 + 0.06, PY0 + 0.20, PORCH_BASE, 0.42, 'M_Deck_Painted')
objs.append(m.build())
m = Mesh('Porch_Roof')
th = 0.12
z_wall, z_out = Z_FLOOR2 + 0.10, Z_FLOOR2 - 0.32
m.prism_x(PX0, PX1, [(PY0 - 0.25, z_out), (FY, z_wall), (FY, z_wall - th), (PY0 - 0.25, z_out - th)], 'M_Roof_Shingle')
m.box(PX0, PX1, PY0 - 0.28, PY0 - 0.22, z_out - 0.20, z_out, 'M_Trim_Painted')
objs.append(m.build())

m = Mesh('Porch_Columns')
n_posts = 6
for i in range(n_posts):
    x = PX0 + 0.15 + i * (PX1 - PX0 - 0.30) / (n_posts - 1)
    m.box(x - 0.07, x + 0.07, PY0 + 0.10, PY0 + 0.24, 0.60, z_out - 0.20, 'M_Trim_Painted')
objs.append(m.build())

m = Mesh('Porch_Rail')
door_x = (XM0 + XM1) / 2
gap0, gap1 = door_x - 1.0, door_x + 1.0
def run(x_a, x_b):
    m.box(x_a, x_b, PY0 + 0.12, PY0 + 0.22, 1.55, 1.62, 'M_Trim_Painted')
    m.box(x_a, x_b, PY0 + 0.12, PY0 + 0.22, 0.68, 0.73, 'M_Trim_Painted')
    x = x_a + 0.05
    while x < x_b - 0.03:
        m.box(x, x + 0.04, PY0 + 0.14, PY0 + 0.20, 0.73, 1.55, 'M_Trim_Painted')
        x += 0.12
def run_y(x_at, y_a, y_b):
    m.box(x_at - 0.05, x_at + 0.05, y_a, y_b, 1.55, 1.62, 'M_Trim_Painted')
    m.box(x_at - 0.05, x_at + 0.05, y_a, y_b, 0.68, 0.73, 'M_Trim_Painted')
    y = y_a + 0.05
    while y < y_b - 0.03:
        m.box(x_at - 0.03, x_at + 0.03, y, y + 0.04, 0.73, 1.55, 'M_Trim_Painted')
        y += 0.12
run_y(PX1 - 0.17, PY0 + 0.24, FY - 0.05)
run_y(PX0 + 0.17, PY0 + 0.24, FY - 0.05)
run(PX0 + 0.22, gap0)
run(gap1, PX1 - 0.22)
objs.append(m.build())

m = Mesh('Porch_Steps')
for k, top in enumerate((0.30, 0.00, -0.30)):
    m.box(door_x - 0.9, door_x + 0.9, PY0 - 0.28 * (k + 1), PY0 - 0.28 * k + 0.02, PORCH_BASE, top, 'M_Granite')
objs.append(m.build())

# --- back deck on the east rear, floor at the first floor level, stairs going west ---------
DZ = Z_FOUND
DX1 = XM1 - 5 * FT                              # property card sketch: 5 ft in from the east end
DX0 = DX1 - DECK
DY0, DY1 = BY_LOW, BY_LOW + DECK
RAIL_H = 0.90
m = Mesh('Deck_Rear')
m.box(DX0, DX1, DY0, DY1, DZ - 0.18, DZ, 'M_Deck_Painted')
for px, py in ((DX0 + 0.15, DY1 - 0.15), (DX1 - 0.15, DY1 - 0.15), (DX0 + 0.15, DY0 + 1.30), (DX1 - 0.15, DY0 + 0.20)):
    m.box(px - 0.07, px + 0.07, py - 0.07, py + 0.07, REAR_GRADE, DZ - 0.18, 'M_Deck_Painted')
# rails: north and east in full, west from the north corner to the stair opening
def rail_x(y, xa, xb):
    m.box(xa, xb, y - 0.03, y + 0.03, DZ + RAIL_H, DZ + RAIL_H + 0.06, 'M_Trim_Painted')
    m.box(xa, xb, y - 0.03, y + 0.03, DZ + 0.08, DZ + 0.13, 'M_Trim_Painted')
    x = xa + 0.06
    while x < xb - 0.04:
        m.box(x, x + 0.04, y - 0.02, y + 0.02, DZ + 0.13, DZ + RAIL_H, 'M_Trim_Painted')
        x += 0.12
def rail_y(x, ya, yb):
    m.box(x - 0.03, x + 0.03, ya, yb, DZ + RAIL_H, DZ + RAIL_H + 0.06, 'M_Trim_Painted')
    m.box(x - 0.03, x + 0.03, ya, yb, DZ + 0.08, DZ + 0.13, 'M_Trim_Painted')
    y = ya + 0.06
    while y < yb - 0.04:
        m.box(x - 0.02, x + 0.02, y, y + 0.04, DZ + 0.13, DZ + RAIL_H, 'M_Trim_Painted')
        y += 0.12
rail_x(DY1 - 0.03, DX0, DX1)
rail_y(DX1 - 0.03, DY0, DY1)
rail_y(DX0 + 0.03, DY0 + 1.10, DY1)
for px, py in ((DX0 + 0.03, DY1 - 0.03), (DX1 - 0.03, DY1 - 0.03), (DX1 - 0.03, DY0 + 0.05), (DX0 + 0.03, DY0 + 1.10)):
    m.box(px - 0.05, px + 0.05, py - 0.05, py + 0.05, DZ, DZ + RAIL_H + 0.08, 'M_Trim_Painted')
objs.append(m.build())

m = Mesh('Deck_Stairs')
steps = 8
runx = 0.28
rise_total = DZ - REAR_GRADE
for i in range(steps):
    z = DZ - (i + 1) * rise_total / steps
    x1 = DX0 - i * runx
    m.box(x1 - runx, x1, DY0, DY0 + 1.0, REAR_GRADE, z + 0.04, 'M_Deck_Painted')
# handrails on both sides, parallel to the nosing line
x_top, x_bot = DX0 - 0.02, DX0 - steps * runx
for yy in (DY0 + 0.97,):   # only the open side, the other side is the house wall
    z_top = DZ + RAIL_H
    z_bot = REAR_GRADE + 0.04 + RAIL_H
    m.prism_y(yy - 0.03, yy + 0.03, [(x_bot, z_bot), (x_top, z_top), (x_top, z_top + 0.06), (x_bot, z_bot + 0.06)], 'M_Trim_Painted')
    for k in range(steps + 1):
        xk = x_top - k * (x_top - x_bot) / steps
        zk = z_top - k * (z_top - z_bot) / steps
        zs = DZ - min(k, steps) * rise_total / steps if k else DZ
        m.box(xk - 0.02, xk + 0.02, yy - 0.02, yy + 0.02, max(zs, REAR_GRADE) + 0.04, zk, 'M_Trim_Painted')
objs.append(m.build())

# --- front door and windows -----------------------------------------------------
objs.append(door('Door_Front', 0.95, 2.05, (door_x - 0.475, FY, Z_FOUND), 0, 'M_Door_Painted'))
m = Mesh('Trim_Door_Front')
m.box(-0.62, 0.62, -0.08, -0.02, 2.05, 2.15, 'M_Trim_Painted')
m.box(-0.62, -0.50, -0.08, -0.02, 0, 2.15, 'M_Trim_Painted')
m.box(0.50, 0.62, -0.08, -0.02, 0, 2.15, 'M_Trim_Painted')
objs.append(m.build((door_x, FY, Z_FOUND)))

win_dx = [-3.9, -2.1, 2.1, 3.9]
for i, dx in enumerate(win_dx):
    room = 'Dining' if i < 2 else 'Living'
    objs.append(window(f'Window_Front_{room}_{i % 2 + 1}', 0.85, 1.45, (door_x + dx, FY, Z_FOUND + 0.60), 0))
for i, dx in enumerate([-3.9, -2.1, 0.0, 2.1, 3.9]):
    objs.append(window(f'Window_Front_Bedroom_{i+1}', 0.85, 1.40, (door_x + dx, FY, Z_FLOOR2 + 0.55), 0))

# --- sides and rear -------------------------------------------------------------
# east gable: first floor, second floor, attic
objs.append(window('Window_East_Living', 0.85, 1.35, (XM1, -2.0, Z_FOUND + 0.75), 90, shutters=False))
objs.append(window('Window_East_Attic', 0.70, 1.05, (XM1, 0.1, Z_EAVE + 0.30), 90, shutters=False))
objs.append(window('Window_West_Attic', 0.70, 1.05, (XM0, 0.1, Z_EAVE + 0.30), -90, shutters=False))
objs.append(window('Window_East_Basement', 0.80, 0.40, (XM1, -2.9, -0.30), 90, shutters=False))
# rear
objs.append(window('Window_Rear_Kitchen', 0.80, 0.85, (XM1 - 7.82, BY_LOW, 1.85), 180, shutters=False))
for i, (x, w, h, z) in enumerate(((2.97, 0.85, 0.85, 4.49), (4.85, 0.85, 0.85, 4.49), (7.88, 0.80, 1.20, 4.10))):
    objs.append(window(f'Window_Rear_Upstairs_{i+1}', w, h, (XM1 - x, BY, z), 180, shutters=False))
objs.append(window('Window_Rear_Bathroom', 0.60, 0.95, (XM1 - 2.2, BY_LOW, 1.75), 180, shutters=False))
# sliding glass door onto the deck: built as a glass unit (frame, two panes, centre rail) so it reads as glass
objs.append(window('Window_Slider', 1.50, 2.05, (XM1 - 3.15 - 0.75, BY_LOW, DZ), 180, shutters=False, vmull=True, half=True))
# the moving leaf of the slider: seen from inside it is the right panel (local -x on this wall) and slides left over the fixed glass
m = Mesh('Door_Slider')
sw_, sh_, st_ = 0.75 - 0.02, 2.05, 0.04
x0_, x1_ = -0.02 - sw_, -0.02
m.box(x0_, x0_ + st_, 0.07, 0.11, 0.02, sh_ - 0.02, 'M_Trim_Painted')
m.box(x1_ - st_, x1_, 0.07, 0.11, 0.02, sh_ - 0.02, 'M_Trim_Painted')
m.box(x0_, x1_, 0.07, 0.11, 0.02, 0.02 + st_, 'M_Trim_Painted')
m.box(x0_, x1_, 0.07, 0.11, sh_ - 0.02 - st_, sh_ - 0.02, 'M_Trim_Painted')
m.box(x0_ + st_, x1_ - st_, 0.085, 0.095, 0.02 + st_, sh_ - 0.02 - st_, 'M_Window_Glass')
objs.append(m.build((XM1 - 3.15 - 0.75, BY_LOW, DZ), 180))
# west wing: two garage doors and the arched window above
# rotation -90 sends the door's local +X toward -Y, so the hinge is at the larger Y
for n, (y, w) in enumerate(((-0.20, 2.60), (2.80, 2.40)), start=1):
    objs.append(door(f'Door_Garage_{n}', w, 2.15, (XW0, y, -GARAGE_DROP), -90, 'M_Garage_Door'))
objs.append(window('Window_Wing_Gable', 1.45, 1.45, (XW0, WING_YC, Z_FOUND + 0.60), -90, shutters=False, vmull=True))
objs.append(window('Window_Wing_Gable_Fan', 0.85, 0.12, (XW0, WING_YC, Z_FOUND + 0.60 + 1.45 + 0.04), -90, shutters=False, arch=True))
# garage side window on the wing front
objs.append(window('Window_Wing_Front_1', 1.10, 1.55, (XW0 + 1.30, WING_FY, Z_FOUND + 0.35), 0, shutters=True))
objs.append(window('Window_Wing_Front_2', 1.10, 1.55, (XW0 + 3.25, WING_FY, Z_FOUND + 0.35), 0, shutters=True))

objs_empties = []
# ===== interior ====================================================================
from math import cos, sin, pi

IX0, IX1 = XM0 + T, XM1 - T                      # main interior x
IY0, IY1 = FY + T, BY_LOW - T                    # main first floor interior y
ZF = Z_FOUND + 0.02                              # finished first floor
STEP_DOWN = 0.14                                 # the family room in the west wing is 5-6 inches below the main floor
WY0, WY1 = WING_YC - WING_HD + T, WING_YC + WING_HD - T
GX1 = -0.55                                      # garage east wall (plane faces the basement)
BX0 = -0.30                                      # basement west wall
STAIR_X0, STAIR_X1 = 2.90, 3.85                  # main stair, with the basement stair under it
STAIR_Y0 = -2.40                                 # foot of the main stair: about 1 m of foyer between it and the front door
STAIR_YN = 0.75                                  # north end of the stairwell (basement door wall); beyond it is the kitchen strip
STAIR_RAIL_END = -0.90                           # the west side is a railing up to here, a solid wall beyond
STAIR_OPEN0 = -2.40                             # the floor opening over the basement stair starts here (all main steps hang over it)
by = {}                                          # extra objects by name


def named(obj):
    by[obj.name] = obj
    return obj


def bbox_world(o):
    from mathutils import Vector
    pts = [o.matrix_world @ Vector(c) for c in o.bound_box]
    return (min(p.x for p in pts), max(p.x for p in pts), min(p.y for p in pts),
            max(p.y for p in pts), min(p.z for p in pts), max(p.z for p in pts))


def overlaps(a, b):
    return not (a[1] < b[0] or b[1] < a[0] or a[3] < b[2] or b[3] < a[2] or a[5] < b[4] or b[5] < a[4])


def carve(target, cutter):
    """Boolean difference applied right away, keeping materials by name."""
    bpy.context.view_layer.update()
    if not overlaps(bbox_world(target), bbox_world(cutter)):
        return
    mod = target.modifiers.new('cut', 'BOOLEAN')
    mod.operation, mod.solver, mod.object = 'DIFFERENCE', 'EXACT', cutter
    try:
        mod.material_mode = 'TRANSFER'
    except Exception:
        pass
    dg = bpy.context.evaluated_depsgraph_get()
    new = bpy.data.meshes.new_from_object(target.evaluated_get(dg))
    old = target.data
    target.modifiers.remove(mod)
    target.data = new
    bpy.data.meshes.remove(old)


def cutter_box(x0, x1, y0, y1, z0, z1, loc=(0, 0, 0), rot=0.0):
    m = Mesh('cutter')
    m.box(x0, x1, y0, y1, z0, z1, 'M_Wall_Interior')
    return m.build(loc, rot)


cutters = []
shell = {n: o for n, o in ((o.name, o) for o in objs) if n in ('Walls_Main', 'Foundation_Main', 'Walls_Wing', 'Foundation_Wing')}

# voids -----------------------------------------------------------------------------
# first floor of the main block
m = Mesh('void')
m.box_m(IX0, IX1, IY0, IY1, Z_FOUND - 0.05, Z_CEIL, 'M_Floor_Hardwood', 'M_Ceiling_Painted', 'M_Wall_Interior')
v_ff = m.build()
# basement under the main block
m = Mesh('void')
m.box_m(BX0, XM1 - 0.25, FY + 0.25, BY_LOW - 0.25, -GARAGE_DROP + 0.01, 0.30, 'M_Floor_Concrete', 'M_Joist_Wood', 'M_Foundation_Concrete')
v_base = m.build()
# garage under the wing and 2.5 m into the main block
m = Mesh('void')
m.box_m(XW0 + T, GX1, WY0, WY1, -GARAGE_DROP + 0.01, 0.30, 'M_Floor_Concrete', 'M_Ceiling_Painted', 'M_Wall_Interior')
v_gar = m.build()
# vaulted family room in the wing
m = Mesh('void')
m.prism_x(XW0 + T, XM0 + 0.05, [(WY0, Z_FOUND - STEP_DOWN), (WY1, Z_FOUND - STEP_DOWN), (WY1, Z_WING_EAVE - 0.10),
                                (WING_YC, Z_WING_EAVE + RISE_WING - 0.30), (WY0, Z_WING_EAVE - 0.10)], 'M_Wall_Interior')
v_fam = m.build()
# stairwell openings: basement stair through the floor, main stair through the ceiling
m = Mesh('void')
m.box(STAIR_X0, STAIR_X1, STAIR_OPEN0, STAIR_YN, Z_FOUND - 0.35, Z_FOUND + 0.10, 'M_Wall_Interior')
v_bst = m.build()
m = Mesh('void')
m.box(STAIR_X0, STAIR_X1, -2.60, 2.00, Z_CEIL - 0.1, Z_FLOOR2 + 1.9, 'M_Wall_Interior')
v_mst = m.build()

carve(shell['Walls_Main'], v_ff)
carve(shell['Walls_Main'], v_mst)
carve(shell['Foundation_Main'], v_base)
carve(shell['Foundation_Main'], v_gar)
carve(shell['Foundation_Main'], v_bst)
carve(shell['Walls_Wing'], v_gar)
carve(shell['Walls_Wing'], v_fam)
carve(shell['Foundation_Wing'], v_gar)

# openings in the shell -------------------------------------------------------------
for (x0, x1, h, loc, rot, r, ins) in OPEN:
    # 1 cm wider than the frame ring so the wall reveal hides inside the frame (coplanar faces flickered)
    cs = [cutter_box(x0 - 0.01, x1 + 0.01, -0.25, 0.45, (ins - 0.01) if r or ins else 0.0, h + 0.01, loc, rot)]
    if r:
        m = Mesh('cutter')
        pts = [(r * cos(pi * k / 16), h + r * sin(pi * k / 16)) for k in range(17)]
        m.prism_y(-0.25, 0.45, [(x, z) for x, z in reversed(pts)], 'M_Wall_Interior')
        cs.append(m.build(loc, rot))
    for c in cs:
        for t_ in shell.values():
            carve(t_, c)
        cutters.append(c)
# openings between the wing and the main rooms (west wall of the main block)
for (ya, yb, zt) in ((-2.60, -1.50, 2.50), (0.40, 2.70, 2.50)):
    c = cutter_box(XM0 - 0.05, XM0 + T + 0.05, ya, yb, ZF - STEP_DOWN, zt)
    carve(shell['Walls_Main'], c)
    cutters.append(c)
# door from the garage into the basement
c = cutter_box(GX1 - 0.05, BX0 + 0.05, -2.70, -1.80, -GARAGE_DROP + 0.02, -GARAGE_DROP + 2.05)
carve(shell['Foundation_Main'], c)
cutters.append(c)

for o in [v_ff, v_base, v_gar, v_fam, v_bst, v_mst] + cutters:
    bpy.data.objects.remove(o, do_unlink=True)

# floors ---------------------------------------------------------------------------
m = Mesh('Floor_Hardwood')
m.box(IX0, IX1, IY0, IY1, Z_FOUND, ZF, 'M_Floor_Hardwood')
fl = named(m.build())
cb = cutter_box(STAIR_X0, STAIR_X1, STAIR_OPEN0, STAIR_YN, Z_FOUND - 0.1, Z_FOUND + 0.1)
carve(fl, cb)
bpy.data.objects.remove(cb, do_unlink=True)
objs.append(fl)
m = Mesh('Floor_Carpet_Family')
m.box(XW0 + T, XM0, WY0, WY1, Z_FOUND - STEP_DOWN, ZF - STEP_DOWN, 'M_Floor_Carpet')
objs.append(m.build())
m = Mesh('Floor_Tile_Bath')
m.box(4.60 + P / 2, IX1, 0.90 + P / 2, IY1, ZF, ZF + 0.01, 'M_Floor_Tile')
objs.append(m.build())

# partitions ------------------------------------------------------------------------
part = Mesh('Partitions_FF')


def wall_y(x, ya, yb, holes=()):
    """A wall along Y at x. holes: (y0, y1, z_top)."""
    cur = ya
    for (h0, h1, zt) in sorted(holes):
        if h0 > cur:
            part.box(x - P / 2, x + P / 2, cur, h0, ZF, Z_CEIL, 'M_Wall_Interior')
        part.box(x - P / 2, x + P / 2, h0, h1, zt, Z_CEIL, 'M_Wall_Interior')
        cur = h1
    if cur < yb:
        part.box(x - P / 2, x + P / 2, cur, yb, ZF, Z_CEIL, 'M_Wall_Interior')


def wall_x(y, xa, xb, holes=()):
    cur = xa
    for (h0, h1, zt) in sorted(holes):
        if h0 > cur:
            part.box(cur, h0, y - P / 2, y + P / 2, ZF, Z_CEIL, 'M_Wall_Interior')
        part.box(h0, h1, y - P / 2, y + P / 2, zt, Z_CEIL, 'M_Wall_Interior')
        cur = h1
    if cur < xb:
        part.box(cur, xb, y - P / 2, y + P / 2, ZF, Z_CEIL, 'M_Wall_Interior')


ZD = ZF + 2.05          # door head
# hall west wall, from the front: hall closet door, solid (pantry behind), cased entrance to the dining room
wall_y(1.00, IY0, -0.40, [(-3.25, -2.49, ZD), (-1.15, -0.45, 2.45)])
wall_y(0.35, IY0, -2.40)                                                # hall closet, west wall
wall_x(-2.40, 0.10, 1.00)                                               # shared wall: hall closet | pantry
wall_y(0.10, -2.40, -1.30)                                              # pantry, west wall
wall_x(-1.30, 0.10, 1.00, [(0.22, 0.88, ZD)])                          # pantry door faces the kitchen side
wall_x(-0.40, IX0, 1.00, [(-1.30, -0.30, 2.45)])                       # dining | kitchen: an entrance to the dining room
# (the stair's west side is a railing, built with the stairs, not a wall)
wall_y(3.90, -1.60, 0.40)                                               # stair, east side: solid for most of its length, open from the front wall to the foot
wall_y(STAIR_X0 - 0.0, STAIR_RAIL_END, STAIR_YN)                        # stair, west side: solid wall over the upper part, railing below it
wall_x(STAIR_YN, 2.90, 3.90, [(3.00, 3.85, ZD)])                        # basement door at the stair head
# (the living room and eating area are one open room: no wall at y = -0.40 east of the stair)
wall_y(4.60, 0.90, IY1, [(1.30, 2.20, ZD)])                             # bath, west wall, door
wall_x(0.90, 4.60, IX1)                                                 # bath, front wall
# (the peninsula against the rear wall, not a pony wall, closes the kitchen toward the family room: see Fixtures_Kitchen)
objs.append(part.build())
named(objs[-1])

# stairs ----------------------------------------------------------------------------
m = Mesh('Stairs_Main')
n_up, tread = 14, 0.23                          # 19 cm risers, like a real stair (13 steps was 21 cm)
rise = (Z_FLOOR2 - Z_FOUND) / n_up
for i in range(n_up):
    y0 = STAIR_Y0 + i * tread
    top_i = Z_FOUND + (i + 1) * rise
    # over the basement stairwell the steps hang as a thin stringer, so the stair below has headroom
    bot_i = ZF if y0 + tread <= STAIR_OPEN0 else max(ZF, top_i - 0.30)
    m.box(STAIR_X0 + 0.02, STAIR_X1 - 0.02, y0, y0 + tread, bot_i, top_i, 'M_Joist_Wood')
m.box(STAIR_X0 + 0.02, STAIR_X1 - 0.02, STAIR_Y0 + n_up * tread - 0.01, 2.0, Z_CEIL, Z_FLOOR2, 'M_Joist_Wood')   # landing
objs.append(m.build())
# open balustrade on the west side of the main stair: newels, balusters and a sloped handrail
m = Mesh('Stair_Railing')
RX = STAIR_X0 + 0.06
RH = 0.90


def nose(y):
    return Z_FOUND + rise + (y - STAIR_Y0) * rise / tread


y_a, y_b = STAIR_Y0 + 0.05, STAIR_Y0 + (n_up - 1) * tread
m.prism_x(RX - 0.035, RX + 0.035, [(y_a, nose(y_a) + RH), (y_b, nose(y_b) + RH), (y_b, nose(y_b) + RH + 0.06), (y_a, nose(y_a) + RH + 0.06)], 'M_Joist_Wood')
for i in range(1, n_up - 1):
    yb = STAIR_Y0 + i * tread + 0.08
    if yb > STAIR_RAIL_END:
        break
    m.box(RX - 0.015, RX + 0.015, yb - 0.015, yb + 0.015, Z_FOUND + (i + 1) * rise, nose(yb) + RH, 'M_Trim_Painted')
for yn in (y_a + 0.04, STAIR_RAIL_END):
    m.box(RX - 0.06, RX + 0.06, yn - 0.06, yn + 0.06, ZF, nose(yn) + RH + 0.14, 'M_Joist_Wood')
objs.append(m.build())
# closed skirt under the hanging steps on the west side, so nobody can step off the side into the stairwell
m = Mesh('Stair_Skirt')
for i in range(n_up):
    y0 = STAIR_Y0 + i * tread
    bot_i = Z_FOUND + (i + 1) * rise - 0.30
    if bot_i > ZF + 0.02 and y0 < STAIR_RAIL_END:
        m.box(STAIR_X0 - 0.02, STAIR_X0 + 0.02, y0, min(y0 + tread, STAIR_YN), ZF, min(bot_i, Z_CEIL), 'M_Wall_Interior')
objs.append(m.build())
m = Mesh('Stairs_Basement')
n_dn, tread_b = 15, 0.25
rise_b = (Z_FOUND + GARAGE_DROP) / n_dn
for i in range(1, n_dn):
    ya = STAIR_YN - 0.15 - i * tread_b
    m.box(STAIR_X0 + 0.02, STAIR_X1 - 0.02, ya, ya + tread_b, -GARAGE_DROP, Z_FOUND - i * rise_b, 'M_Joist_Wood')
objs.append(m.build())

# interior doors --------------------------------------------------------------------
# hall doors open into the hall (rotation -90 turns the leaf's +Y toward +X)
objs.append(door('Door_Pantry', 0.66, 2.05, (0.22, -1.30, ZF), 0, 'M_Trim_Painted', interior=True))
objs.append(door('Door_HallCloset', 0.76, 2.05, (1.00, -2.49, ZF), -90, 'M_Trim_Painted', interior=True))
objs.append(door('Door_Basement', 0.85, 2.05, (3.00, STAIR_YN, ZF), 0, 'M_Trim_Painted', interior=True))
objs.append(door('Door_Bath', 0.90, 2.05, (4.60, 1.30, ZF), 90, 'M_Trim_Painted', interior=True))
objs.append(door('Door_Garage_Basement', 0.90, 2.05, (-0.425, -1.80, -GARAGE_DROP + 0.02), -90, 'M_Trim_Painted', interior=True))

# fixtures (simple masses; props and furniture are separate game assets) ---------------
m = Mesh('Fixtures_Kitchen')
PEN = 0.62                                                                         # peninsula depth
m.box(IX0 + PEN, 0.90, IY1 - 0.62, IY1, ZF, ZF + 0.90, 'M_Cabinet_Painted')      # rear counter, sink under the window
m.box(IX0 + PEN, 0.90, IY1 - 0.64, IY1, ZF + 0.90, ZF + 0.94, 'M_Counter')
m.box(IX0 + PEN, -1.00, IY1 - 0.35, IY1, ZF + 1.55, ZF + 2.35, 'M_Cabinet_Painted')   # upper cabinets
m.box(0.00, 0.90, IY1 - 0.35, IY1, ZF + 1.55, ZF + 2.35, 'M_Cabinet_Painted')
# peninsula: joined to the rear wall at the west end, bar side facing east, dishwasher in its east face
m.box(IX0, IX0 + PEN, 1.50, IY1, ZF, ZF + 0.90, 'M_Cabinet_Painted')
m.box(IX0, IX0 + PEN + 0.14, 1.48, IY1, ZF + 0.90, ZF + 0.94, 'M_Counter')
m.box(IX0 + PEN, IX0 + PEN + 0.03, 1.75, 2.35, ZF + 0.04, ZF + 0.86, 'M_Appliance_Steel')   # dishwasher
m.box(IX0, IX0 + 0.85, -0.38, 0.30, ZF, ZF + 1.80, 'M_Appliance_Steel')           # refrigerator, west end by the family room
m.box(-2.00, -1.40, IY1 - 0.65, IY1 - 0.05, ZF, ZF + 0.92, 'M_Appliance_Steel')    # range
objs.append(m.build())
m = Mesh('Fixtures_Family')
fx0, fx1 = XM0 - 2.2 - 0.20, XM0 - 0.8 + 0.20
ZFW = ZF - STEP_DOWN                                                               # the family room floor
m.box(fx0, fx1, WY1 - 0.40, WY1, ZFW, ZFW + 1.10, 'M_Fireplace_White')            # fireplace surround
m.box(fx0 - 0.08, fx1 + 0.08, WY1 - 0.50, WY1, ZFW + 1.10, ZFW + 1.18, 'M_Fireplace_White')
m.box(fx0 + 0.25, fx1 - 0.25, WY1 - 0.38, WY1 - 0.30, ZFW + 0.10, ZFW + 0.95, 'M_Cabinet_Painted')
objs.append(m.build())
m = Mesh('Fixtures_Bath')
m.box(4.85, 5.35, IY1 - 0.70, IY1, ZF, ZF + 0.40, 'M_Appliance_White')            # toilet
m.box(5.55, 6.15, IY1 - 0.52, IY1, ZF, ZF + 0.85, 'M_Cabinet_Painted')            # vanity
m.box(6.30, 6.95, IY1 - 0.70, IY1, ZF, ZF + 0.95, 'M_Appliance_White')            # washer
m.box(6.30, 6.95, IY1 - 0.70, IY1, ZF + 1.00, ZF + 1.95, 'M_Appliance_White')     # dryer
objs.append(m.build())
m = Mesh('Fixtures_Basement')
zb0 = -GARAGE_DROP + 0.01
m.box(3.95, 4.55, 2.00, 2.75, zb0, zb0 + 1.50, 'M_Appliance_Steel')                # furnace
m.box(4.85, 5.40, 2.15, 2.70, zb0, zb0 + 1.50, 'M_Appliance_White')                # water heater
for px, py in ((1.60, -0.30), (5.00, -0.30)):         # steel posts
    m.box(px - 0.05, px + 0.05, py - 0.05, py + 0.05, zb0, 0.30, 'M_Appliance_Steel')
objs.append(m.build())
m = Mesh('Fixtures_Garage')
m.box(-3.80, -1.10, WY1 - 0.35, WY1, zb0, zb0 + 0.30, 'M_Cabinet_Painted')         # low shelf
m.box(-3.80, -1.10, WY1 - 0.35, WY1, zb0 + 0.90, zb0 + 0.95, 'M_Cabinet_Painted')
objs.append(m.build())

# lights and switches for the game to bind, one pair per room ---------------------
for room, (lx, ly, lz), (sx, sy) in (
    ('Foyer', (2.0, -2.0, Z_CEIL - 0.1), (1.2, -0.5)), ('Dining', (-0.9, -2.0, Z_CEIL - 0.1), (0.9, -0.6)),
    ('Living', (5.5, -2.0, Z_CEIL - 0.1), (4.0, -0.5)), ('Kitchen', (-0.5, 1.2, Z_CEIL - 0.1), (0.8, -0.3)),
    ('Eating', (3.7, 1.4, Z_CEIL - 0.1), (4.5, 0.5)), ('Bath', (5.8, 1.9, Z_CEIL - 0.1), (4.7, 1.2)),
    ('Family', (-5.1, -0.3, Z_WING_EAVE + 0.5), (-3.0, -1.0)), ('Basement', (3.0, 1.0, 0.2), (3.1, 0.6)),
    ('Garage', (-4.0, -0.3, 0.2), (-0.6, 1.3))):
    for kind, (ex, ey, ez) in (('Light', (lx, ly, lz)), ('Switch', (sx, sy, 1.20))):
        e = bpy.data.objects.new(f'{kind}_{room}', None)
        e.empty_display_type, e.empty_display_size, e.location = 'PLAIN_AXES', 0.15, (ex, ey, ez)
        coll.objects.link(e)
        objs_empties.append(e)

def box_project_uv(o):
    me = o.data
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.faces.ensure_lookup_table()
    layer = bm.loops.layers.uv.get('UVMap') or bm.loops.layers.uv.new('UVMap')
    for f in bm.faces:
        n = f.normal
        ax = max(range(3), key=lambda i: abs(n[i]))
        for lp in f.loops:
            c = lp.vert.co
            lp[layer].uv = ((c.y, c.z), (c.x, c.z), (c.x, c.y))[ax]
    bm.to_mesh(me)
    bm.free()


for o in objs:
    if o.type == 'MESH':
        while len(o.data.uv_layers) > 1:
            o.data.uv_layers.remove(o.data.uv_layers[-1])
        box_project_uv(o)

# shared house empty so the game can place and rotate the whole thing
root_empty = bpy.data.objects.new('House_62_Alene_Lane', None)
coll.objects.link(root_empty)
for o in objs + objs_empties:
    o.parent = root_empty
    o.matrix_parent_inverse = root_empty.matrix_world.inverted()
    if o.type == 'MESH':
        o.data.polygons.foreach_set('use_smooth', [False] * len(o.data.polygons))

dims = {'x': (XW0, XM1), 'y': (PY0, DY1), 'main': [MAIN_W, MAIN_D], 'wing': [WING_W, WING_D]}
with TemporaryDirectory() as tmp, chdir(tmp):
    bpy.ops.wm.save_as_mainfile(filepath=str(out/'house.blend'), compress=True)
print('saved', out/'house.blend', len(objs), 'objects')

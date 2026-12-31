"""Run: blender -b --factory-startup -P blender/scripts/house_1_tibbetts.py

Builds 1 Tibbetts Hill Rd (exterior only) into blender/houses/1-tibbetts-hill-rd/house.blend.
Meters, front faces -Y, +X is the viewer's right, origin on the ground at the centre of the
combined footprint. Overall size follows the town building outline (about 19 by 10 m).
Shapes, heights and window positions are read from private street-level reference photos
and are approximate. Everything here is deterministic.

A 1.5-story cape: main block with the ridge parallel to the road, entry portico with a gable
dormer over it, an enclosed sunporch at the left end, an open carport at the right, a brick
chimney, white clapboards and navy shutters.
"""
import bpy
import bmesh
from math import hypot
from pathlib import Path

root = Path(__file__).resolve().parents[1]
out = root/'houses/1-tibbetts-hill-rd'
out.mkdir(parents=True, exist_ok=True)

# Linear RGB. Names match the shared Unreal materials; colors come from the look table.
PALETTE = {
    'M_Siding_Vinyl': (0.80, 0.79, 0.74),
    'M_Trim_Painted': (0.88, 0.88, 0.86),
    'M_Roof_Shingle': (0.05, 0.048, 0.05),
    'M_Roof_Carport': (0.13, 0.075, 0.045),
    'M_Window_Glass': (0.12, 0.17, 0.22),
    'M_Shutter_Painted': (0.012, 0.02, 0.06),
    'M_Door_Painted': (0.02, 0.035, 0.03),
    'M_Foundation_Concrete': (0.30, 0.30, 0.29),
    'M_Brick_Red': (0.20, 0.055, 0.04),
    'M_Granite': (0.28, 0.29, 0.30),
    'M_Asphalt': (0.045, 0.045, 0.048),
    'M_Stone_Wall': (0.17, 0.14, 0.10),
    'M_Hedge_Green': (0.012, 0.05, 0.012),
    'M_Fence_Navy': (0.01, 0.02, 0.05),
    'M_Sign_Red': (0.5, 0.02, 0.02),
    'M_Sign_White': (0.8, 0.8, 0.8),
    'M_Hydrant_Red': (0.4, 0.02, 0.02),
    'M_Hydrant_Yellow': (0.5, 0.35, 0.02),
    'M_Pole_Gray': (0.12, 0.12, 0.12),
}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = 'METRIC'
scene.unit_settings.scale_length = 1.0
coll = bpy.data.collections.new('House_1_Tibbetts_Hill_Rd')
scene.collection.children.link(coll)

mats = {}
for name, (r, g, b) in PALETTE.items():
    m = bpy.data.materials.new(name)
    m.diffuse_color = (r, g, b, 1)
    m.use_nodes = True
    m.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (r, g, b, 1)
    m.node_tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = 0.35 if name == 'M_Window_Glass' else 0.75
    mats[name] = m


def finish(name, bm, mat):
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces[:])
    mesh = bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(mats[mat])
    obj = bpy.data.objects.new(name, mesh)
    coll.objects.link(obj)
    return obj


def box(name, mat, x0, x1, y0, y1, z0, z1):
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co.x = x1 if v.co.x > 0 else x0
        v.co.y = y1 if v.co.y > 0 else y0
        v.co.z = z1 if v.co.z > 0 else z0
    return finish(name, bm, mat)


def prism(name, mat, poly, axis, a0, a1):
    """Extrude a polygon given as (u, z) along a world axis. axis 'x': u is world Y. axis 'y': u is world X."""
    bm = bmesh.new()

    def world(u, z, a):
        return (a, u, z) if axis == 'x' else (u, a, z)
    ring0 = [bm.verts.new(world(u, z, a0)) for u, z in poly]
    ring1 = [bm.verts.new(world(u, z, a1)) for u, z in poly]
    bm.faces.new(ring0)
    bm.faces.new(ring1[::-1])
    n = len(poly)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new([ring0[i], ring0[j], ring1[j], ring1[i]])
    return finish(name, bm, mat)


def chevron(base, ridge, half, rise, overhang, thick):
    """Gable roof section: a shingle slab over a ridge, as a closed (u, z) polygon centred on u = 0.
    base is the eave height, half the horizontal run to the ridge, rise the ridge height above base."""
    slope = hypot(half, rise)
    dx, dz = half/slope, rise/slope            # slope direction (toward the ridge)
    nx, nz = -dz, dx                           # upward normal of the left slope
    ext = overhang/dx                          # length along the slope for the horizontal overhang
    ue, ze = -half - overhang, base - dz*ext
    bl = (ue - nx*thick, ze - nz*thick)        # underside of the eave edge
    return [(ue, ze), (0.0, base + rise), (-ue, ze), (-bl[0], bl[1]), (0.0, base + rise - thick/nz), bl]


def shift(poly, du):
    return [(u + du, z) for u, z in poly]


# ---------------------------------------------------------------- layout
# Fitted to the town building outline in the house frame (x right, front toward the road): main block x -7.23 to 3.13,
# wing 2.45 m wider on the west, carport 3.13 to 9.68, front wall at y 3.67 (here -Y0), porch to 5.0, back wall at -5.0.
X0, X1 = -7.23, 3.13          # main block (the west wing adds 2.4 m beyond X0)
Y0, Y1 = -3.67, 5.0           # front and back walls
YM = (Y0 + Y1)/2
SILL = 0.45                   # finished floor above the grade at the front door
EAVE, RIDGE = 4.3, 7.1
HALF = (Y1 - Y0)/2
OH = 0.35                     # eave overhang
DOOR_X = -2.2                 # centre of the front door, on the town's front walkway
# The foundation reaches below zero so the house sits on a sloping lot.
FOOT = -1.4

# Siding: the walls are solid prisms. A thin course board is laid every 0.14 m over the big flat walls.
box('Foundation_Main', 'M_Foundation_Concrete', X0 - 0.05, X1 + 0.05, Y0 - 0.05, Y1 + 0.05, FOOT, SILL)
# The wall's top sits just under the roof slab so the two never share a surface.
wall = [(Y0, SILL), (Y1, SILL), (Y1, EAVE - 0.14), (YM, RIDGE - 0.3), (Y0, EAVE - 0.14)]
prism('Wall_Main', 'M_Siding_Vinyl', wall, 'x', X0, X1)


def courses(prefix, mat, face, lo, hi, z0, z1, extent=None):
    """Lap-siding courses on a flat wall. face: '-y' | '+y' | '-x' | '+x'. lo..hi along the wall."""
    z = z0
    index = 0
    while z + 0.13 <= z1:
        top = z + 0.13
        h = top
        if face == '-y':
            box(f'{prefix}_{index}', mat, lo, hi, Y0 - 0.035 if extent is None else extent - 0.035, Y0 if extent is None else extent, z, h)
        index += 1
        z += 0.14


def trim_board(name, x0, x1, y0, y1, z0, z1):
    return box(name, 'M_Trim_Painted', x0, x1, y0, y1, z0, z1)


# Front lap siding on the main block (above and below the windows alike: they sit on top).
z = SILL + 0.05
i = 0
while z + 0.13 < EAVE - 0.1:
    box(f'Siding_Front_{i}', 'M_Siding_Vinyl', X0 + 0.1, X1 - 0.1, Y0 - 0.03, Y0, z, z + 0.125)
    box(f'Siding_Back_{i}', 'M_Siding_Vinyl', X0 + 0.1, X1 - 0.1, Y1, Y1 + 0.03, z, z + 0.125)
    z += 0.14
    i += 1
z = SILL + 0.05
i = 0
while z + 0.13 < EAVE - 0.1:
    box(f'Siding_Left_{i}', 'M_Siding_Vinyl', X0 - 0.03, X0, Y0 + 0.1, Y1 - 0.1, z, z + 0.125)
    z += 0.14
    i += 1

z = SILL + 0.05
i = 0
while z + 0.13 < EAVE - 0.1:
    box(f'Siding_Right_{i}', 'M_Siding_Vinyl', X1, X1 + 0.03, Y0 + 0.1, Y1 - 0.1, z, z + 0.125)
    z += 0.14
    i += 1

# Corner boards, water table, frieze under the eaves.
for n, (cx, cy) in enumerate([(X0, Y0), (X1, Y0), (X0, Y1), (X1, Y1)]):
    trim_board(f'Corner_{n}', cx - 0.09, cx + 0.09, cy - 0.09, cy + 0.09, SILL, EAVE)
trim_board('WaterTable_Front', X0 - 0.06, X1 + 0.06, Y0 - 0.07, Y0 + 0.01, SILL, SILL + 0.22)
trim_board('Frieze_Front', X0 - 0.06, X1 + 0.06, Y0 - 0.08, Y0 + 0.01, EAVE - 0.22, EAVE)
trim_board('Frieze_Back', X0 - 0.06, X1 + 0.06, Y1 - 0.01, Y1 + 0.08, EAVE - 0.22, EAVE)

# Main roof, with the gable-end rakes as white boards.
roof = chevron(EAVE, RIDGE, HALF, RIDGE - EAVE, OH, 0.16)
prism('Roof_Main', 'M_Roof_Shingle', shift([(u + YM, z) for u, z in roof], 0.0), 'x', X0 - 0.3, X1 + 0.3)
for side, x in (('L', X0 - 0.46), ('R', X1 + 0.30)):
    rake = [(u + YM, z + 0.03) for u, z in roof]       # beside the slab, never inside it
    prism(f'Rake_{side}', 'M_Trim_Painted', rake, 'x', x, x + 0.16)

# Exterior brick chimney on the east gable end, up through the carport roof past the ridge.
CHY = Y0 + 2.6
box('Chimney', 'M_Brick_Red', X1, X1 + 0.7, CHY - 0.45, CHY + 0.45, FOOT, RIDGE + 0.6)
box('Chimney_Cap', 'M_Granite', X1 - 0.05, X1 + 0.75, CHY - 0.5, CHY + 0.5, RIDGE + 0.6, RIDGE + 0.72)


# ---------------------------------------------------------------- windows and shutters
def local_frame(facing, wall):
    """Returns f(a, o, z) -> world (x, y, z): a runs along the wall, o outward from it."""
    if facing == '-y':
        return lambda a, o, zz: (a, wall - o, zz)
    if facing == '+y':
        return lambda a, o, zz: (-a, wall + o, zz)
    if facing == '-x':
        return lambda a, o, zz: (wall - o, -a, zz)
    return lambda a, o, zz: (wall + o, a, zz)


def lbox(name, mat, f, facing, a0, a1, o0, o1, z0, z1):
    p = f(a0, o0, z0)
    q = f(a1, o1, z1)
    box(name, mat, min(p[0], q[0]), max(p[0], q[0]), min(p[1], q[1]), max(p[1], q[1]), min(p[2], q[2]), max(p[2], q[2]))


def window(tag, facing, wall, a, zc, w=0.85, h=1.45, shutters=True, panes=2):
    f = local_frame(facing, wall)
    c = 0.09                                    # casing width
    z0, z1 = zc - h/2, zc + h/2
    a0, a1 = a - w/2, a + w/2
    # casing: head, sill (with a thin drip), two sides
    lbox(f'{tag}_CasingHead', 'M_Trim_Painted', f, facing, a0 - c, a1 + c, 0.0, 0.07, z1, z1 + c + 0.03)
    lbox(f'{tag}_CasingL', 'M_Trim_Painted', f, facing, a0 - c, a0, 0.0, 0.07, z0, z1)
    lbox(f'{tag}_CasingR', 'M_Trim_Painted', f, facing, a1, a1 + c, 0.0, 0.07, z0, z1)
    lbox(f'{tag}_Sill', 'M_Trim_Painted', f, facing, a0 - c - 0.03, a1 + c + 0.03, 0.0, 0.1, z0 - 0.05, z0)
    # glass set back, meeting rail and muntins
    lbox(f'{tag}_Glass', 'M_Window_Glass', f, facing, a0, a1, -0.03, 0.015, z0, z1)
    lbox(f'{tag}_Rail', 'M_Trim_Painted', f, facing, a0, a1, 0.0, 0.05, zc - 0.03, zc + 0.03)
    for k in range(1, panes):
        am = a0 + (a1 - a0)*k/panes
        lbox(f'{tag}_Mullion{k}', 'M_Trim_Painted', f, facing, am - 0.02, am + 0.02, 0.0, 0.045, z0, z1)
    if shutters:
        sw = 0.42
        for side, (s0, s1) in (('L', (a0 - c - 0.04 - sw, a0 - c - 0.04)), ('R', (a1 + c + 0.04, a1 + c + 0.04 + sw))):
            lbox(f'{tag}_Shutter{side}', 'M_Shutter_Painted', f, facing, s0, s1, 0.0, 0.05, z0 - 0.05, z1 + 0.05)
            for k in range(1, 8):
                zz = z0 - 0.05 + (h + 0.1)*k/8
                lbox(f'{tag}_Slat{side}{k}', 'M_Shutter_Painted', f, facing, s0 + 0.04, s1 - 0.04, 0.0, 0.07, zz - 0.012, zz + 0.012)


# Front of the main block: one shuttered window left of the portico, a pair with outer shutters to its right.
window('Win_Front_0', '-y', Y0, -5.3, SILL + 1.45)
for n, a in enumerate((0.4, 1.5)):
    window(f'Win_Front_P{n}', '-y', Y0, a, SILL + 1.45, shutters=False)
for n, (a0, a1) in enumerate(((-0.55, -0.13), (2.03, 2.45))):
    box(f'Front_Shutter_{n}', 'M_Shutter_Painted', a0, a1, Y0 - 0.05, Y0, SILL + 0.65, SILL + 2.3)
# West end, behind the wing: a shuttered window.
# Back and gable-end windows.
# On the back wall, a runs opposite to world X, so these are x = -5.5, -2.5 and 0.8.
for n, a in enumerate((5.5, 2.5, -0.8)):
    window(f'Win_Back_{n}', '+y', Y1, a, SILL + 1.45, shutters=False)
window('Win_Back_Up', '+y', Y1, 4.0, SILL + 3.2, shutters=False)
window('Win_GableL', '-x', X0, -YM, EAVE + 0.95, w=0.8, h=1.3)         # gable window, navy shutters
box('Gable_Vent', 'M_Trim_Painted', X0 - 0.06, X0, YM - 0.22, YM + 0.22, EAVE + 2.05, EAVE + 2.45)
window('Win_GableR', '+x', X1, 2.3, EAVE + 0.95, w=0.8, h=1.3, shutters=False)


# ---------------------------------------------------------------- entry portico and dormer
PW = 2.9                    # portico width
PD = 1.45                   # portico depth
PORCH_TOP = SILL            # porch floor
f = local_frame('-y', Y0)
box('Porch_Floor', 'M_Foundation_Concrete', DOOR_X - PW/2, DOOR_X + PW/2, Y0 - PD, Y0, FOOT, PORCH_TOP)
box('Step_1', 'M_Granite', DOOR_X - 0.9, DOOR_X + 0.9, Y0 - PD - 0.35, Y0 - PD, FOOT, PORCH_TOP - 0.22)
box('Step_0', 'M_Granite', DOOR_X - 1.0, DOOR_X + 1.0, Y0 - PD - 0.7, Y0 - PD - 0.35, FOOT, PORCH_TOP - 0.44)
# Door with casing and a glass light.
DW, DH = 0.95, 2.05
box('Door_Front', 'M_Door_Painted', DOOR_X - DW/2, DOOR_X + DW/2, Y0 - 0.06, Y0 + 0.02, PORCH_TOP, PORCH_TOP + DH)
box('Door_Glass', 'M_Window_Glass', DOOR_X - 0.3, DOOR_X + 0.3, Y0 - 0.075, Y0 - 0.03, PORCH_TOP + 1.05, PORCH_TOP + 1.85)
trim_board('DoorCasing_L', DOOR_X - DW/2 - 0.1, DOOR_X - DW/2, Y0 - 0.07, Y0 + 0.02, PORCH_TOP, PORCH_TOP + DH + 0.1)
trim_board('DoorCasing_R', DOOR_X + DW/2, DOOR_X + DW/2 + 0.1, Y0 - 0.07, Y0 + 0.02, PORCH_TOP, PORCH_TOP + DH + 0.1)
trim_board('DoorCasing_Head', DOOR_X - DW/2 - 0.1, DOOR_X + DW/2 + 0.1, Y0 - 0.07, Y0 + 0.02, PORCH_TOP + DH, PORCH_TOP + DH + 0.12)
# Posts and the small gabled roof with a white pediment.
PEAK = 0.95
for n, px in enumerate((DOOR_X - PW/2 + 0.12, DOOR_X + PW/2 - 0.12)):
    box(f'Porch_Post_{n}', 'M_Trim_Painted', px - 0.07, px + 0.07, Y0 - PD + 0.05, Y0 - PD + 0.19, PORCH_TOP, PORCH_TOP + 2.55)
box('Porch_Beam', 'M_Trim_Painted', DOOR_X - PW/2, DOOR_X + PW/2, Y0 - PD + 0.02, Y0 - PD + 0.22, PORCH_TOP + 2.55, PORCH_TOP + 2.73)
ped = [(DOOR_X + du, PORCH_TOP + 2.73 + dz) for du, dz in ((-PW/2 - 0.04, 0.0), (PW/2 + 0.04, 0.0), (0.0, PEAK - 0.12))]
prism('Porch_Pediment', 'M_Trim_Painted', ped, 'y', Y0 - PD + 0.02, Y0 - PD + 0.14)
proof = chevron(PORCH_TOP + 2.73, 0, PW/2, PEAK, 0.2, 0.1)
prism('Porch_Roof', 'M_Roof_Shingle', [(u + DOOR_X, z) for u, z in proof], 'y', Y0 - PD - 0.2, Y0 + 0.02)

# Dormer above the portico.
DX = DOOR_X
DWID = 1.0                  # half width
roof_z = lambda y: EAVE + (y - Y0)/HALF*(RIDGE - EAVE)
dorm_y0 = Y0 + 0.9
dorm_y1 = Y0 + 3.4
wall_top = roof_z(dorm_y0) + 1.35
dorm_wall = [(DX - DWID, roof_z(dorm_y0) - 0.6), (DX + DWID, roof_z(dorm_y0) - 0.6), (DX + DWID, wall_top),
             (DX, wall_top + 0.7), (DX - DWID, wall_top)]
prism('Dormer_Wall', 'M_Siding_Vinyl', dorm_wall, 'y', dorm_y0, dorm_y1)
droof = chevron(wall_top, 0, DWID, 0.85, 0.28, 0.12)
prism('Dormer_Roof', 'M_Roof_Shingle', [(u + DX, z) for u, z in droof], 'y', dorm_y0 - 0.25, dorm_y1)
window('Win_Dormer', '-y', dorm_y0, DX, wall_top - 0.7, w=0.8, h=1.05, shutters=False)
for n, dx in enumerate((-DWID, DWID)):
    trim_board(f'Dormer_Corner_{n}', DX + dx - 0.07, DX + dx + 0.07, dorm_y0 - 0.07, dorm_y0 + 0.02, roof_z(dorm_y0) - 0.1, wall_top)
trim_board('Dormer_Fascia', DX - DWID - 0.28, DX + DWID + 0.28, dorm_y0 - 0.3, dorm_y0 - 0.2, wall_top - 0.05, wall_top + 0.05)


# ---------------------------------------------------------------- west wing (one story, hip roof)
# It projects 2.4 m in front of the west gable. Its end faces the corner road with a ribbon of three windows
# between navy shutters and a single shuttered window; its side faces the road with two windows.
SX0, SX1 = X0 - 2.4, X0
SY0, SY1 = Y0 + 0.55, Y0 + 6.75
SH = 2.95
box('Foundation_Wing', 'M_Foundation_Concrete', SX0 - 0.05, SX1, SY0 - 0.05, SY1 + 0.05, FOOT, SILL)
box('Wall_Wing', 'M_Siding_Vinyl', SX0, SX1, SY0, SY1, SILL, SH - 0.1)
z = SILL + 0.05
i = 0
while z + 0.13 < SH - 0.15:
    box(f'Siding_WingW_{i}', 'M_Siding_Vinyl', SX0 - 0.03, SX0, SY0 + 0.1, SY1 - 0.1, z, z + 0.125)
    box(f'Siding_WingF_{i}', 'M_Siding_Vinyl', SX0 + 0.1, SX1 - 0.1, SY0 - 0.03, SY0, z, z + 0.125)
    z += 0.14
    i += 1
for n, a in enumerate((-(SY0 + 1.3), -(SY0 + 2.35), -(SY0 + 3.4))):
    window(f'Win_Wing_W{n}', '-x', SX0, a, SILL + 1.35, w=0.82, h=1.45, shutters=False)
box('Wing_Shutter_L', 'M_Shutter_Painted', SX0 - 0.06, SX0, SY0 + 0.34, SY0 + 0.76, SILL + 0.6, SILL + 2.15)
box('Wing_Shutter_R', 'M_Shutter_Painted', SX0 - 0.06, SX0, SY0 + 3.94, SY0 + 4.36, SILL + 0.6, SILL + 2.15)
window('Win_Wing_W3', '-x', SX0, -(SY0 + 5.35), SILL + 1.45, w=0.7, h=1.1)
for n, a in enumerate((SX0 + 0.75, SX0 + 1.65)):
    window(f'Win_Wing_F{n}', '-y', SY0, a, SILL + 1.35, w=0.55, h=1.45, shutters=False)
for n, (cx, cy) in enumerate([(SX0, SY0), (SX0, SY1), (SX1, SY1)]):
    trim_board(f'Wing_Corner_{n}', cx - 0.08, cx + 0.08, cy - 0.08, cy + 0.08, SILL, SH - 0.1)


def hip_roof(name, mat, x0, x1, y0, y1, z0, rise, oh, thick=0.1):
    """Hip roof over a rectangle; the ridge runs along the longer side."""
    bx0, bx1, by0, by1 = x0 - oh, x1 + oh, y0 - oh, y1 + oh
    bm = bmesh.new()
    inset = (bx1 - bx0)/2 if (bx1 - bx0) < (by1 - by0) else (by1 - by0)/2
    if (bx1 - bx0) < (by1 - by0):
        top = [((bx0 + bx1)/2, by0 + inset), ((bx0 + bx1)/2, by1 - inset)]
    else:
        top = [(bx0 + inset, (by0 + by1)/2), (bx1 - inset, (by0 + by1)/2)]
    base = [bm.verts.new((bx0, by0, z0)), bm.verts.new((bx1, by0, z0)), bm.verts.new((bx1, by1, z0)), bm.verts.new((bx0, by1, z0))]
    r = [bm.verts.new((x, y, z0 + rise)) for x, y in top]
    if (bx1 - bx0) < (by1 - by0):
        bm.faces.new([base[0], base[1], r[0]]); bm.faces.new([base[1], base[2], r[1], r[0]])
        bm.faces.new([base[2], base[3], r[1]]); bm.faces.new([base[3], base[0], r[0], r[1]])
    else:
        bm.faces.new([base[0], base[1], r[1], r[0]]); bm.faces.new([base[1], base[2], r[1]])
        bm.faces.new([base[2], base[3], r[0], r[1]]); bm.faces.new([base[3], base[0], r[0]])
    bm.faces.new(base[::-1])
    return finish(name, bm, mat)


hip_roof('Roof_Wing', 'M_Roof_Shingle', SX0, SX1, SY0, SY1, SH - 0.1, 0.85, 0.35)


# ---------------------------------------------------------------- carport (right, open)
CX0, CX1 = X1, 9.35
CY0, CY1 = Y0 + 0.0, Y0 + 7.9
CZ_IN, CZ_OUT = 3.35, 2.6
# Sloped slab, a section in (x, z) extruded along Y.
sect = [(CX0, CZ_IN), (CX1 + 0.35, CZ_OUT), (CX1 + 0.35, CZ_OUT - 0.1), (CX0, CZ_IN - 0.1)]
prism('Carport_Roof', 'M_Roof_Carport', sect, 'y', CY0 - 0.25, CY1 + 0.25)
# White fascia on the three open edges.
fascia = [(CX0, CZ_IN), (CX1 + 0.35, CZ_OUT), (CX1 + 0.35, CZ_OUT - 0.2), (CX0, CZ_IN - 0.2)]
prism('Carport_Fascia_Front', 'M_Trim_Painted', fascia, 'y', CY0 - 0.31, CY0 - 0.25)
prism('Carport_Fascia_Back', 'M_Trim_Painted', fascia, 'y', CY1 + 0.25, CY1 + 0.31)
box('Carport_Fascia_End', 'M_Trim_Painted', CX1 + 0.35, CX1 + 0.41, CY0 - 0.31, CY1 + 0.31, CZ_OUT - 0.2, CZ_OUT + 0.0)
for n, (px, py) in enumerate([(CX1 - 0.1, CY0 + 0.05), (CX1 - 0.1, (CY0 + CY1)/2), (CX1 - 0.1, CY1 - 0.05),
                              ((CX0 + CX1)/2 + 0.3, CY0 + 0.05), ((CX0 + CX1)/2 + 0.3, CY1 - 0.05)]):
    top = CZ_IN - (px - CX0)/(CX1 + 0.35 - CX0)*(CZ_IN - CZ_OUT) - 0.1
    box(f'Carport_Post_{n}', 'M_Trim_Painted', px - 0.06, px + 0.06, py - 0.06, py + 0.06, 0.0, top)
# Where the carport meets the main gable end: a white flashing board.
trim_board('Carport_Ledger', X1 - 0.02, X1 + 0.04, CY0 - 0.25, CY1 + 0.25, CZ_IN - 0.15, CZ_IN + 0.05)

# The town's driveway already runs up to the carport's front edge, but nothing is mapped under the roof, where
# the photos show solid asphalt. The slab reaches 0.8 m below the entry grade so it follows a gentle slope and
# stands 3 cm above it so it never fights the ground underneath.
box('Paving_Carport', 'M_Asphalt', X1 + 0.05, CX1 + 0.3, Y0 + 0.1, CY1 + 0.3, -0.8, 0.03)


# ---------------------------------------------------------------- site: wall, hedge, fence, hydrant, sign
# site.json comes from gis/colonials.py: polylines in the house frame (metres, x right, y toward the road), laid
# along the town's road edge. Blender's front is -Y, so y flips.
import json as _json
from math import cos, sin, pi
site_file = out/'site.json'
if site_file.exists():
    site = _json.loads(site_file.read_text())

    def sweep(name, mat, path, profile):
        """Extrude a closed (across, z) profile along a polyline (Blender x, y)."""
        bm = bmesh.new()
        rings = []
        for i, (px, py) in enumerate(path):
            ax, ay = path[max(i - 1, 0)]
            bx, by = path[min(i + 1, len(path) - 1)]
            tx, ty = bx - ax, by - ay
            n = hypot(tx, ty) or 1.0
            nx, ny = -ty/n, tx/n
            rings.append([bm.verts.new((px + nx*a, py + ny*a, z)) for a, z in profile])
        for i in range(len(rings) - 1):
            for j in range(len(profile)):
                k = (j + 1) % len(profile)
                bm.faces.new([rings[i][j], rings[i][k], rings[i + 1][k], rings[i + 1][j]])
        bm.faces.new(rings[0][::-1])
        bm.faces.new(rings[-1])
        return finish(name, bm, mat)

    def flip(points):
        return [(x, -y) for x, y in points]

    wall = flip(site['wall'])
    sweep('Site_Wall', 'M_Stone_Wall', wall, [(-0.38, -1.8), (0.38, -1.8), (0.34, 0.5), (-0.34, 0.5)])
    sweep('Site_Hedge', 'M_Hedge_Green', wall, [(-0.6, 0.45), (0.6, 0.45), (0.6, 1.2), (0.48, 1.75), (0.22, 1.98),
                                                  (-0.22, 1.98), (-0.48, 1.75), (-0.6, 1.2)])
    fence = flip(site['fence'])
    sweep('Site_Fence', 'M_Fence_Navy', fence, [(-0.03, -0.4), (0.03, -0.4), (0.03, 1.9), (-0.03, 1.9)])
    sweep('Site_FenceRail', 'M_Fence_Navy', fence, [(0.03, 1.55), (0.1, 1.55), (0.1, 1.65), (0.03, 1.65)])
    run = 0.0
    for i in range(len(fence) - 1):
        run += hypot(fence[i + 1][0] - fence[i][0], fence[i + 1][1] - fence[i][1])
        if i % 3 == 0:
            fx, fy = fence[i]
            box(f'Site_FencePost_{i}', 'M_Fence_Navy', fx - 0.07, fx + 0.07, fy - 0.07, fy + 0.07, -0.4, 2.0)

    def cylinder(name, mat, x, y, z0, z1, radius, sides=14):
        bm = bmesh.new()
        bot = [bm.verts.new((x + radius*cos(2*pi*k/sides), y + radius*sin(2*pi*k/sides), z0)) for k in range(sides)]
        top = [bm.verts.new((x + radius*cos(2*pi*k/sides), y + radius*sin(2*pi*k/sides), z1)) for k in range(sides)]
        bm.faces.new(bot[::-1])
        bm.faces.new(top)
        for k in range(sides):
            m = (k + 1) % sides
            bm.faces.new([bot[k], bot[m], top[m], top[k]])
        return finish(name, bm, mat)

    hx, hy = site['hydrant']
    hy = -hy
    cylinder('Site_Hydrant_Body', 'M_Hydrant_Red', hx, hy, -0.3, 0.55, 0.13)
    cylinder('Site_Hydrant_Cap', 'M_Hydrant_Yellow', hx, hy, 0.55, 0.72, 0.15)
    box('Site_Hydrant_Nozzle', 'M_Hydrant_Red', hx - 0.24, hx + 0.24, hy - 0.06, hy + 0.06, 0.25, 0.37)
    bx, by = site['bollard']
    cylinder('Site_Bollard', 'M_Hydrant_Red', bx, -by, -0.4, 1.25, 0.07)
    sx, sy = site['stop']
    sy = -sy
    box('Site_StopPole', 'M_Pole_Gray', sx - 0.03, sx + 0.03, sy - 0.03, sy + 0.03, -0.5, 2.7)
    # An octagon facing +X, toward traffic coming from the east on Tibbetts Hill Rd.
    for name, mat, radius, dx in (('Site_StopBack', 'M_Sign_White', 0.38, 0.045), ('Site_StopFace', 'M_Sign_Red', 0.33, 0.06)):
        bm = bmesh.new()
        ring0 = [bm.verts.new((sx, sy + radius*cos(pi/8 + 2*pi*k/8), 2.35 + radius*sin(pi/8 + 2*pi*k/8))) for k in range(8)]
        ring1 = [bm.verts.new((sx + dx, sy + radius*cos(pi/8 + 2*pi*k/8), 2.35 + radius*sin(pi/8 + 2*pi*k/8))) for k in range(8)]
        bm.faces.new(ring0[::-1])
        bm.faces.new(ring1)
        for k in range(8):
            m = (k + 1) % 8
            bm.faces.new([ring0[k], ring0[m], ring1[m], ring1[k]])
        finish(name, bm, mat)
    box('Site_StopBar', 'M_Sign_White', sx + 0.055, sx + 0.07, sy - 0.2, sy + 0.2, 2.31, 2.39)

bpy.ops.wm.save_as_mainfile(filepath=str(out/'house.blend'))
print('SAVED', out/'house.blend', len(coll.objects), 'objects')

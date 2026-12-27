"""Export 62 Alene Lane for Unreal. Run: blender -b blender/houses/62-alene-lane/house.blend -P blender/scripts/export_house_62.py

Writes SM_House62.fbx (shell, collision), SM_House62_Doors.fbx (doors, no collision) and one SM_House62_GarageN.fbx per garage door to
blender/exports/houses/62-alene-lane/, plus materials.json (linear RGB, roughness per slot).
The origin is moved to the front door threshold at ground level, the same place the game
anchors the house frame (Exploration.cpp, APilotHome). The house faces -Y here; Unreal flips Y,
so the actor turns it 180 degrees.
"""
import bpy
import json
from pathlib import Path

repo = Path(bpy.data.filepath).resolve().parents[3]
out = repo/'blender/exports/houses/62-alene-lane'
out.mkdir(parents=True, exist_ok=True)

door = bpy.data.objects['Door_Front']
door_x = door.matrix_world.translation.x + 0.475      # the door's origin is its hinge edge
front_y = door.matrix_world.translation.y
root = bpy.data.objects['House_62_Alene_Lane']
root.location = (-door_x, -front_y, 0.0)
bpy.context.view_layer.update()

meshes = [o for o in bpy.data.objects if o.type == 'MESH' and not o.name.startswith('Site_')]
garage = [o for o in meshes if o.name.startswith('Door_Garage_') and not o.name.endswith('Basement')]
doors = [o for o in meshes if o.name.startswith('Door_') and o not in garage]
shell = [o for o in meshes if o not in doors and o not in garage]


def export(objs, name):
    bpy.ops.object.select_all(action='DESELECT')
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[0]
    bpy.ops.export_scene.fbx(filepath=str(out/(name + '.fbx')), use_selection=True, object_types={'MESH'},
                             axis_forward='-Y', axis_up='Z', use_mesh_modifiers=True, mesh_smooth_type='FACE',
                             use_tspace=True, bake_anim=False)
    tris = sum(len(o.data.polygons) for o in objs)
    print('exported', name, len(objs), 'objects', tris, 'faces')


export(shell, 'SM_House62')
# Every door is its own mesh so the game can swing it. Each object's origin is its hinge edge: write those
# (in game actor space, centimetres: X mirrored because Unreal flips Y and the actor turns the mesh half a circle)
# into a table the game code includes. The leaf opens toward its local +Y, which is a yaw of -90 degrees there.
lines = []
for o in sorted(doors, key=lambda d: d.name):
    export([o], 'SM_House62_' + o.name)
    h = o.matrix_world.translation
    lines.append('{TEXT("%s"), FVector(%.1f, %.1f, %.1f)},' % (o.name, -h.x * 100, h.y * 100, h.z * 100))
inc = repo/'src/OpenGoffstown/Source/OpenGoffstown/PilotHomeDoors.inc'
inc.write_text('// Written by blender/scripts/export_house_62.py. Do not edit.\n' + '\n'.join(lines) + '\n')
SECTIONS = 4


def cut_sections(o):
    """Slice a garage door into horizontal panels, as a real sectional door is, so the game can roll them
    along a track (vertical, round the bend, then flat under the ceiling)."""
    import bmesh
    zs = [v.co.z for v in o.data.vertices]          # the door is only turned about Z, so local Z is the height
    z0, z1 = min(zs), max(zs)
    parts = []
    for k in range(SECTIONS):
        a = z0 + (z1 - z0) * k / SECTIONS
        b = z0 + (z1 - z0) * (k + 1) / SECTIONS
        mesh = o.data.copy()
        bm = bmesh.new()
        bm.from_mesh(mesh)
        if k > 0:
            r = bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, a), plane_no=(0, 0, 1), clear_inner=True)
        if k < SECTIONS - 1:
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=(0, 0, b), plane_no=(0, 0, 1), clear_outer=True)
        bm.to_mesh(mesh)
        bm.free()
        part = bpy.data.objects.new('%s_S%d' % (o.name, k), mesh)
        part.matrix_world = o.matrix_world
        bpy.context.scene.collection.objects.link(part)
        parts.append(part)
    return parts


for index, o in enumerate(sorted(garage, key=lambda g: g.name), 1):
    for k, part in enumerate(cut_sections(o)):
        export([part], 'SM_House62_Garage%d_S%d' % (index, k))    # the game rolls each panel up its track

mats = {}
for o in meshes:
    for m in o.data.materials:
        s = m.node_tree.nodes['Principled BSDF']
        base = s.inputs['Base Color'].default_value
        mats[m.name] = [round(base[0], 4), round(base[1], 4), round(base[2], 4), round(s.inputs['Roughness'].default_value, 3)]
(out/'materials.json').write_text(json.dumps(mats, indent=2, sort_keys=True))
(out/'placement.json').write_text(json.dumps({'door_x_m': door_x, 'front_y_m': front_y}, indent=2))

"""Run in UnrealEditor-Cmd with PythonScriptPlugin and legacy FBX import enabled."""
from pathlib import Path
import json
import unreal as u

folder = Path(__file__).resolve().parent
dest = '/Game/Vehicles/Q5'
tools = u.AssetToolsHelpers.get_asset_tools()
assets = u.EditorAssetLibrary
edit = u.MaterialEditingLibrary
palette = json.loads((folder.parent/'vehicles/q5/paint.json').read_text())
materials = {}
for name,(r,g,b,m,t) in palette.items():
    key = 'Q5_'+name
    path = dest+'/M_'+key
    mat = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
        'M_'+key,dest,u.Material,u.MaterialFactoryNew())
    # Reuse connected constants. Unreal may root expressions used by the car CDO.
    def constant(prop,cls,y):
        existing = edit.get_material_property_input_node(mat,prop)
        if existing:
            assert isinstance(existing,cls), (name,prop)
            return existing
        node = edit.create_material_expression(mat,cls,-400,y)
        assert edit.connect_material_property(node,'',prop)
        return node
    color = constant(u.MaterialProperty.MP_BASE_COLOR,u.MaterialExpressionConstant3Vector,-250)
    color.set_editor_property('constant',u.LinearColor(r,g,b,1))
    for y,value,prop in [(0,m,u.MaterialProperty.MP_METALLIC),(150,t,u.MaterialProperty.MP_ROUGHNESS)]:
        node = constant(prop,u.MaterialExpressionConstant,y)
        node.set_editor_property('r',value)
    edit.recompile_material(mat)
    assets.save_loaded_asset(mat,False)
    materials[key]=mat

for name in ('SM_Q5','SM_Q5Wheel'):
    task = u.AssetImportTask()
    task.filename = str(folder.parent/'exports/vehicles/q5'/(name+'.fbx'))
    task.destination_path = dest
    task.automated = task.replace_existing = True
    opts = u.FbxImportUI()
    opts.import_materials = opts.import_textures = opts.import_as_skeletal = False
    data = opts.static_mesh_import_data
    data.set_editor_property('normal_import_method',u.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS_AND_TANGENTS)
    data.set_editor_property('combine_meshes',True)
    data.set_editor_property('auto_generate_collision',False)
    data.set_editor_property('generate_lightmap_u_vs',False)
    task.options = opts
    tools.import_asset_tasks([task])
    mesh = task.get_objects()[0]
    bounds = mesh.get_bounding_box()
    expected = 466.3 if name == 'SM_Q5' else 72
    assert abs(bounds.max.x - bounds.min.x - expected) < 2, (name,bounds)
    slots = [m.material_slot_name for m in mesh.get_editor_property('static_materials')]
    print('Q5CHECK',name,bounds,slots)
    for index,slot in enumerate(slots):
        mesh.set_material(index,materials[str(slot)])
    assert assets.save_loaded_asset(mesh,False)

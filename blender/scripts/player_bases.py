"""Original player blockouts and shared skinning. Run in Blender background mode."""
import json
import math
from pathlib import Path
import bpy
import bmesh
from mathutils import Euler, Matrix, Quaternion, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

BASE = Path(__file__).resolve().parents[1]
SOURCE = BASE / "characters"
EXPORT = BASE / "exports" / "characters"
BASES = (
    ("Trail", .92, (.53,.28,.15), (.12,.31,.43), (.22,.18,.12)),
    ("Field", 1, (.33,.145,.075), (.16,.28,.15), (.12,.17,.22)),
    ("Workshop", 1.12, (.19,.077,.04), (.42,.19,.09), (.18,.18,.21)),
    ("Peels", 1.06, (.96,.76,.10), (.96,.76,.10), (.94,.74,.09)),
)

FINGERS = ("thumb", "index", "middle", "ring", "pinky")


def finger_joints(finger):
    if finger == "thumb":
        return ((.651,-.048,1.025),(.668,-.061,1.025),
                (.684,-.066,1.014),(.699,-.057,1.003))
    i=FINGERS.index(finger)-1
    length=(.040,.048,.046,.038)[i]
    y=-.050+i*.017
    x=.678-i*.003
    z=.996+i*.002
    return tuple((x+length*t,y-.005*t,z-length*t*.75) for t in (0,.44,.76,1))


def make_rig():
    data = bpy.data.armatures.new("PlayerSkeleton")
    rig = bpy.data.objects.new("PlayerRig", data)
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.mode_set(mode="EDIT")

    def bone(name, start, end, parent=None):
        b = data.edit_bones.new(name)
        b.head, b.tail = start, end
        if parent:
            b.parent = data.edit_bones[parent]

    def upright(name, a, b, parent=None):
        bone(name, (0,0,a), (0,0,b), parent)

    upright("root", 0, .1)
    upright("pelvis", .94, 1.02, "root")
    upright("spine_01", 1.02, 1.15, "pelvis")
    upright("spine_02", 1.15, 1.26, "spine_01")
    upright("spine_03", 1.26, 1.43, "spine_02")
    upright("neck_01", 1.43, 1.53, "spine_03")
    upright("head", 1.53, 1.79, "neck_01")
    for side, sign in (("l",1), ("r",-1)):
        def p(x,y,z):
            return x*sign,y,z
        shoulder, elbow, wrist = p(.20,0,1.4), p(.44,0,1.2), p(.62,-.025,1.04)
        hip,knee,ankle = p(.106,0,.96),p(.12,-.025,.53),p(.12,0,.09)
        toe = p(.12,-.11,.053)
        for n,a,b,parent in (
            ("clavicle",(0,0,1.4),shoulder,"spine_03"),
            ("upperarm",shoulder,elbow,"clavicle_"+side),
            ("lowerarm",elbow,wrist,"upperarm_"+side),
            ("hand",wrist,p(.72,-.03,.96),"lowerarm_"+side),
            ("thigh",hip,knee,"pelvis"),("calf",knee,ankle,"thigh_"+side),
            ("foot",ankle,toe,"calf_"+side),("ball",toe,p(.12,-.182,.041),"foot_"+side),
        ):
            bone(n+"_"+side,a,b,parent)
        for finger in FINGERS:
            joints=finger_joints(finger)
            parent="hand_"+side
            for i in range(3):
                segment=f"{finger}_{i+1:02}_{side}"
                bone(segment,p(*joints[i]),p(*joints[i+1]),parent)
                data.edit_bones[segment].align_roll(Vector((0,1,0)))
                parent=segment
    bpy.ops.object.mode_set(mode="OBJECT")
    return rig


def fuse_weighted_surface(vertices, faces, weights, slots, fused_slots):
    """Fuse overlapping core volumes, then transfer materials and skin weights."""
    source = [i for i, slot in enumerate(slots) if slot in fused_slots]
    source_vertices = sorted({vertex for i in source for vertex in faces[i]})
    remap = {original: index for index, original in enumerate(source_vertices)}
    coords = [vertices[i] for i in source_vertices]
    polygons = [tuple(remap[v] for v in faces[i]) for i in source]
    surface = BVHTree.FromPolygons(coords, polygons)
    nearest = KDTree(len(coords))
    for index, position in enumerate(coords):
        nearest.insert(position, index)
    nearest.balance()

    mesh = bpy.data.meshes.new("Peels_UnionSource")
    mesh.from_pydata(coords, [], polygons)
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.recalc_face_normals(bm, faces=list(bm.faces))
    bm.to_mesh(mesh)
    bm.free()
    obj = bpy.data.objects.new("Peels_UnionSource", mesh)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    mesh.remesh_voxel_size = .009
    bpy.ops.object.voxel_remesh()
    smooth = obj.modifiers.new("Soften joins", "SMOOTH")
    smooth.factor, smooth.iterations = .65, 5
    bpy.ops.object.modifier_apply(modifier=smooth.name)
    reduce = obj.modifiers.new("Reduce surface triangles", "DECIMATE")
    reduce.ratio = .42
    bpy.ops.object.modifier_apply(modifier=reduce.name)

    first = len(vertices)
    core_weights = []
    for vertex in obj.data.vertices:
        vertices.append(vertex.co.copy())
        blended = {}
        for _, index, distance in nearest.find_n(vertex.co, 8):
            factor = 1 / max(distance,.008)**2
            for bone, weight in weights[source_vertices[index]].items():
                blended[bone] = blended.get(bone,0) + weight*factor
        total = sum(blended.values())
        core_weights.append({bone: weight/total for bone,weight in blended.items()})
    neighbors = [[] for _ in core_weights]
    for edge in obj.data.edges:
        a,b = edge.vertices
        neighbors[a].append(b)
        neighbors[b].append(a)
    for _ in range(4):
        smoothed = []
        for index, current in enumerate(core_weights):
            mixed = {bone: value*.5 for bone,value in current.items()}
            if neighbors[index]:
                share = .5 / len(neighbors[index])
                for adjacent in neighbors[index]:
                    for bone,value in core_weights[adjacent].items():
                        mixed[bone] = mixed.get(bone,0) + value*share
            smoothed.append(mixed)
        core_weights = smoothed
    def smoothstep(value):
        t = min(max(value,0),1)
        return t*t*(3-2*t)

    for vertex,mixed in zip(obj.data.vertices,core_weights):
        x,_,z = vertex.co
        side = "l" if x > 0 else "r"
        # Assign weight from a continuous field at the overlaps. Nearest-vertex
        # transfer alone gives opposing sides of the join conflicting influences.
        shoulder = smoothstep((z-1.22)/.12) * smoothstep((1.54-z)/.10)
        shoulder *= smoothstep((abs(x)-.10)/.07) * smoothstep((.37-abs(x))/.06)
        hip = smoothstep((z-.77)/.08) * smoothstep((1.065-z)/.075)
        hip *= smoothstep((.30-abs(x))/.075)
        for strength, parent, child, blend in (
            (shoulder,"spine_03",f"upperarm_{side}",smoothstep((abs(x)-.135)/.19)),
            (hip,"pelvis",f"thigh_{side}",smoothstep((.99-z)/.16)),
        ):
            if strength <= 0:
                continue
            mixed = {bone: value*(1-strength) for bone,value in mixed.items()}
            mixed[parent] = mixed.get(parent,0) + strength*(1-blend)
            mixed[child] = mixed.get(child,0) + strength*blend
        strongest = sorted(mixed.items(), key=lambda item: -item[1])[:4]
        total = sum(value for _,value in strongest)
        weights.append({bone: value/total for bone,value in strongest})

    keep = [i for i, slot in enumerate(slots) if slot not in fused_slots]
    result_faces = [faces[i] for i in keep]
    result_slots = [slots[i] for i in keep]
    for face in obj.data.polygons:
        result_faces.append(tuple(v+first for v in face.vertices))
        _, _, index, _ = surface.find_nearest(face.center)
        result_slots.append(slots[source[index]])
    bpy.data.objects.remove(obj, do_unlink=True)
    return result_faces, result_slots


def model(rig, data):
    name,width,skin,top,pants = data
    workshop = name == "Workshop"
    peels = name == "Peels"
    colors = {"Skin":skin,"Top":top,"Trousers":pants,
              "Boots":(.045,.044,.04),"Hair":tuple(c*.21 for c in skin),
              "Eye":(.68,.66,.61),"Pupil":(.03,.026,.021),
              "Lips":(skin[0]*.66,skin[1]*.51,skin[2]*.54),
              "TopTrim":tuple(c*.60 for c in top),"Sole":(.115,.10,.082)}
    if workshop:
        colors.update({"Stitch":(.51,.33,.21), "Hardware":(.11,.105,.083),
                       "SafetyTape":(.68,.48,.15)})
    if peels:
        # A yellow banana with bare yellow limbs, dark eyes, a brown stem and brown shoes.
        colors.update({"Peel":(.97,.78,.10), "Lining":(.99,.90,.52),
                       "Visor":(.025,.017,.012), "Lens":(.14,.60,.65),
                       "Hardware":(.32,.17,.06), "Leaf":(.99,.90,.52),
                       "Webbing":(.97,.78,.10), "Badge":(.94,.39,.09),
                       "Boots":(.30,.16,.07), "Sole":(.17,.09,.04)})
        roughness = {"Visor": .20, "Lens": .27, "Peel": .47, "Hardware": .42}
        (SOURCE/"peels_palette.json").write_text(json.dumps({
            f"Peels_{key}": [*value, roughness.get(key,.78)]
            for key,value in colors.items()
        },indent=2)+"\n")
    materials = []
    for key,c in colors.items():
        mat = bpy.data.materials.new(name+"_"+key)
        mat.diffuse_color = (*c,1)
        mat.use_nodes = True
        shader = mat.node_tree.nodes.get("Principled BSDF")
        shader.inputs["Base Color"].default_value = (*c, 1)
        shader.inputs["Roughness"].default_value = {
            "Visor": .20, "Lens": .27, "Peel": .47, "Hardware": .42
        }.get(key,.78)
        materials.append(mat)
    vertices, faces, weights, slots = [], [], [], []
    def rings(rows, surface, direction=(0,1,0), n=16, ridge=0.):
        start = len(vertices)
        for i,(center,r1,r2,bones) in enumerate(rows):
            axis = Vector(rows[min(i+1,len(rows)-1)][0])-Vector(rows[max(i-1,0)][0])
            across = Vector(direction).cross(axis).normalized()
            depth = axis.cross(across).normalized()
            for j in range(n):
                angle = math.tau*j/n
                bulge = 1+ridge*math.cos(5*angle+.3)
                vertices.append(Vector(center)+across*r1*bulge*math.cos(angle)+depth*r2*bulge*math.sin(angle))
                weights.append(bones)
        new = [tuple(reversed(range(start,start+n)))]
        for i in range(len(rows)-1):
            a = start+i*n
            for j in range(n):
                k=(j+1)%n
                new.append((a+j,a+k,a+n+k,a+n+j))
        new.append(tuple(range(start+(len(rows)-1)*n,start+len(rows)*n)))
        faces.extend(new)
        slots.extend([list(colors).index(surface)]*len(new))

    def vertical(rows,surface,x=0,y=0):
        rings([((x,y,z),a,b,w) for z,a,b,w in rows],surface)

    def one(bone):
        return {bone:1}

    def patch(points, surface, groups):
        """A shallow garment panel. Place its front surface outside the garment."""
        start = len(vertices)
        n = len(points)
        vertices.extend(Vector(point) + Vector((0,depth,0))
                        for depth in (0,.008) for point in points)
        weights.extend(groups * 2)
        faces.extend([tuple(range(start,start+n)), tuple(reversed(range(start+n,start+2*n)))])
        for i in range(n):
            j=(i+1)%n
            faces.append((start+i,start+j,start+n+j,start+n+i))
        slots.extend([list(colors).index(surface)]*(n+2))

    torso_start = len(faces)
    vertical([(z,a*width,b,one(bone)) for z,a,b,bone in (
        (.93,.164,.105,"pelvis"),(1.04,.17,.110,"pelvis"),
        (1.16,.176,.117,"spine_01"),(1.30,.203,.128,"spine_02"),
        (1.40,.212,.106,"spine_03"),(1.446,.08,.073,"spine_03")
    )],"Top")
    vertical([(.878,.164,.107,one("pelvis")),(1,.167,.110,one("pelvis"))],"Trousers")
    torso_end = len(faces)
    if workshop:
        # A canvas work jacket has a curved front. Narrow panels follow its surface.
        vertical([(.95,.185,.114,one("pelvis")),(.974,.188,.117,one("pelvis")),
                  (1.004,.184,.115,one("pelvis"))],"TopTrim")
        for lo,hi,y0,y1,k0,k1 in (
            (1.00,1.16,-.118,-.122,"pelvis","spine_01"),
            (1.16,1.30,-.122,-.133,"spine_01","spine_02"),
            (1.30,1.415,-.133,-.105,"spine_02","spine_03"),
        ):
            patch([(-.008,y0,lo),(.008,y0,lo),(.008,y1,hi),(-.008,y1,hi)],
                  "TopTrim",[one(k0),one(k0),one(k1),one(k1)])
        zipper=one("spine_03")
        patch([(-.013,-.121,1.398),(.013,-.121,1.398),(.011,-.115,1.431),
               (-.011,-.115,1.431)],"Hardware",[zipper]*4)
        for sign in (-1,1):
            def cx(x,y,z):
                return (x*sign,y,z)
            chest=[one("spine_02"),one("spine_02"),one("spine_03"),one("spine_03")]
            patch([cx(.041,-.135,1.245),cx(.112,-.12,1.245),cx(.117,-.119,1.322),
                   cx(.041,-.136,1.322)],"TopTrim",chest)
            patch([cx(.037,-.141,1.311),cx(.119,-.123,1.311),cx(.119,-.119,1.334),
                   cx(.037,-.138,1.334)],"Stitch",chest)
            patch([cx(.049,-.142,1.347),cx(.111,-.129,1.347),cx(.111,-.128,1.358),
                   cx(.049,-.141,1.358)],"SafetyTape",[one("spine_03")]*4)
    vertical([(1.413,.063,.056,one("neck_01")),(1.55,.06,.055,one("neck_01"))],"Skin")
    head=one("head")
    vertical([(z,w*width,d,head) for z,w,d in (
        (1.51,.042,.055),(1.54,.065,.074),(1.59,.083,.083),
        (1.66,.088,.091),(1.729,.079,.082),(1.775,.019,.026)
    )],"Skin",y=-.012)
    crown = {"Trail": (1.794, -.006), "Field": (1.81, .007), "Workshop": (1.785, .022)}
    crown_height, crown_offset = crown.get(name,crown["Workshop"])
    rings([
        ((0,.021,1.672),.092*width,.078,head),
        ((0,.010,1.722),.095*width,.097,head),
        ((crown_offset,-.014,crown_height-.021),.064*width,.072,head),
        ((crown_offset,.002,crown_height),.019,.027,head),
    ],"Hair")
    vertical([(1.588,.012,.011,head),(1.608,.018,.026,head),
              (1.636,.012,.01,head)],"Skin",y=-.099)
    rings([
        ((-.023,-.086,1.567),.002,.002,head),
        ((-.009,-.095,1.568),.004,.004,head),
        ((.009,-.095,1.568),.004,.004,head),
        ((.023,-.086,1.567),.002,.002,head),
    ],"Lips")
    if workshop:
        # Chiseled lower face and a narrow moving highlight along the lip.
        rings([
            ((-.030,-.077,1.557),.003,.004,head),
            ((-.018,-.090,1.548),.007,.006,head),
            ((0,-.093,1.543),.011,.008,head),
            ((.018,-.090,1.548),.007,.006,head),
            ((.030,-.077,1.557),.003,.004,head),
        ],"Skin",n=12)
    vertical([(1.421,.072,.070,one("spine_03")),
              (1.44,.078,.072,one("spine_03")),
              (1.449,.075,.068,one("spine_03"))],"TopTrim")
    for side, sign in (("l",1),("r",-1)):
        def limb(rows,surface,direction=(0,1,0)):
            rings([((x*sign,y,z),a,b,{(k if k=="pelvis" else k+"_"+side):v for k,v in w.items()})
                   for x,y,z,a,b,w in rows],surface,direction)

        vertical([(1.621,.012,.003,head),(1.631,.017,.007,head),
                  (1.639,.011,.003,head)],"Eye",.036*sign,-.097)
        vertical([(1.622,.004,.002,head),(1.631,.007,.004,head),
                  (1.638,.004,.002,head)],"Pupil",.036*sign,-.102)
        rings([
            ((.020*sign,-.105,1.652),.002,.002,head),
            ((.038*sign,-.105,1.657),.004,.003,head),
            ((.056*sign,-.098,1.655),.002,.002,head),
        ],"Hair")
        vertical([(1.57,.007,.009,head),(1.614,.012,.016,head),
                  (1.651,.006,.01,head)],"Skin",.089*width*sign)
        limb([
            (.18,0,1.413,.073,.079,one("upperarm")),
            (.30,0,1.317,.064,.067,one("upperarm")),
            (.413,0,1.223,.051,.052,{"upperarm":.75,"lowerarm":.25}),
            (.456,0,1.185,.046,.048,{"upperarm":.25,"lowerarm":.75}),
            (.53,-.013,1.113,.044,.042,one("lowerarm")),
            (.622,-.025,1.041,.029,.032,one("lowerarm"))
        ],"Top")
        limb([(.594,-.021,1.065,.034,.036,one("lowerarm")),
              (.622,-.025,1.039,.033,.036,one("lowerarm"))],"TopTrim")
        limb([(.612,-.025,1.047,.03,.03,one("hand")),
              (.653,-.025,1.016,.034,.029,one("hand")),
              (.685,-.025,.990,.033,.021,one("hand"))],"Skin")
        for finger in FINGERS:
            a,b,c,d=(Vector(p) for p in finger_joints(finger))
            first,second,third=(f"{finger}_{i:02}" for i in range(1,4))
            radius=.012 if finger=="thumb" else .008
            limb([
                (*a.lerp(b,-.40),radius,radius,{"hand":.8,first:.2}),
                (*a,radius,radius,{"hand":.3,first:.7}),
                (*a.lerp(b,.55),radius*.94,radius*.94,one(first)),
                (*b,radius*.91,radius*.91,{first:.52,second:.48}),
                (*b.lerp(c,.55),radius*.83,radius*.83,one(second)),
                (*c,radius*.78,radius*.78,{second:.53,third:.47}),
                (*c.lerp(d,.65),radius*.69,radius*.69,one(third)),
                (*d,radius*.30,radius*.30,one(third)),
            ],"Skin",(0,1,0))
        limb([
            (.106,0,.978,.095,.108,one("pelvis")),
            (.11,0,.817,.091,.104,one("thigh")),
            (.12,-.025,.56,.06,.068,{"thigh":.7,"calf":.3}),
            (.12,-.022,.49,.064,.068,{"thigh":.25,"calf":.75}),
            (.12,0,.31,.062,.064,one("calf")),
            (.12,0,.113,.043,.049,one("calf"))
        ] if not peels else [
            # Slim, slightly bowed legs that come out from under the fruit.
            (.050,.004,.980,.062,.068,one("pelvis")),
            (.082,.000,.800,.068,.074,one("thigh")),
            (.108,-.010,.680,.066,.072,one("thigh")),
            (.121,-.026,.545,.052,.058,{"thigh":.55,"calf":.45}),
            (.121,-.024,.485,.053,.058,{"thigh":.2,"calf":.8}),
            (.121,-.006,.360,.047,.052,one("calf")),
            (.121,0,.230,.042,.047,one("calf")),
            (.121,0,.113,.040,.046,one("calf"))
        ],"Trousers")
        limb([
            (.12,.064,.05,.041,.037,one("foot")),
            (.12,.009,.057,.052,.055,one("foot")),
            (.12,-.088,.044,.056,.037,{"foot":.55,"ball":.45}),
            (.12,-.181,.04,.041,.024,one("ball"))
        ],"Boots",(0,0,1))
        limb([
            (.12,.065,.024,.043,.013,one("foot")),
            (.12,.007,.025,.053,.019,one("foot")),
            (.12,-.087,.023,.057,.017,{"foot":.55,"ball":.45}),
            (.12,-.182,.024,.043,.012,one("ball"))
        ],"Sole",(0,0,1))
    if peels:
        # Replace the humanoid chest and head with a single curved fruit.
        # Retain the original rigged limbs so hands, feet and seats stay aligned.
        keep = [i for i, face in enumerate(faces)
                if not torso_start <= i < torso_end
                and not all(set(weights[v]) == {"head"} for v in face)]
        faces = [faces[i] for i in keep]
        slots = [slots[i] for i in keep]
        head = one("head")
        rings([(center, a, b, bones) for center, a, b, bones in (
            ((-.030,.205,.690),.026,.026,one("pelvis")),
            ((-.030,.185,.725),.058,.052,one("pelvis")),
            ((-.032,.155,.775),.092,.080,one("pelvis")),
            ((-.036,.115,.825),.118,.102,one("pelvis")),
            ((-.042,.075,.870),.142,.120,one("pelvis")),
            ((-.048,.042,.940),.165,.134,one("pelvis")),
            ((-.052,.014,1.030),.185,.144,one("pelvis")),
            ((-.058,0,1.130),.205,.152,one("pelvis")),
            ((-.045,0,1.22),.235,.162,one("spine_01")),
            ((.003,0,1.38),.226,.145,one("spine_02")),
            ((.046,0,1.53),.183,.120,{"spine_03":.70,"head":.30}),
            ((.082,0,1.66),.140,.094,head),
            ((.139,.014,1.78),.091,.072,head),
            ((.179,.019,1.845),.047,.044,head),
        )],"Peel",n=40,ridge=.04)
        rings([((x,y,z),a,b,head) for x,y,z,a,b in (
            (.164,.019,1.825,.047,.042),(.192,.029,1.875,.036,.033),
            (.217,.037,1.900,.032,.029),
        )],"Hardware",n=20)
        # Two curl lengths and a green seam distinguish the peel silhouette.
        for curl, color in (
            ([((.145,.028,1.75),.056,.018),((.228,.063,1.723),.060,.018),
              ((.276,.123,1.625),.048,.014),((.276,.154,1.514),.034,.011),
              ((.245,.178,1.465),.009,.005)],"Lining"),
            ([((.107,.062,1.74),.046,.018),((.017,.11,1.738),.052,.018),
              ((-.061,.156,1.695),.040,.014),((-.103,.174,1.636),.018,.007),
              ((-.118,.159,1.608),.004,.003)],"Leaf"),
        ):
            rings([(center,a,b,head) for center,a,b in curl],color,n=24)
        for x, tilt in ((.011,-.007),(.125,.004)):
            rings([((x,-.118-curve,z+tilt),a,b,head) for z,curve,a,b in (
                (1.573,0,.012,.007),(1.593,.008,.029,.012),
                (1.628,.008,.031,.012),(1.654,0,.018,.007),
            )],"Visor",n=24)
            vertical([(1.615+tilt,.005,.003,head),(1.629+tilt,.008,.004,head),
                      (1.635+tilt,.004,.002,head)],"Lining",x-.008,-.140)
        rings([((x,y,z),a,b,head) for x,y,z,a,b in (
            (.025,-.135,1.552,.004,.003),(.046,-.143,1.536,.008,.005),
            (.077,-.140,1.533,.012,.006),(.112,-.129,1.543,.005,.003)
        )],"Visor",n=16)
        # The satchel is dropped: the fruit stands bare.
        if False:
            rings([((-.13,.115,z),a,b,one("pelvis")) for z,a,b in (
                (.908,.070,.037),(.932,.119,.056),(1.065,.114,.055),
                (1.090,.075,.038)
            )],"Leaf",n=28)
        for side, sign in (("l",1),("r",-1)):
            rings([((sign*x,y,z),a,b,w) for x,y,z,a,b,w in (
                (.10,.002,1.425,.079,.079,one("spine_03")),
                (.172,.002,1.414,.084,.080,{"spine_03":.55,f"upperarm_{side}":.45}),
                (.249,0,1.36,.065,.068,one(f"upperarm_{side}")),
            )],"Peel",n=20)
            rings([((.12*sign,0,z),a,b,w) for z,a,b,w in (
                (.047,.043,.049,one(f"foot_{side}")),
                (.087,.047,.055,{f"foot_{side}":.65,f"calf_{side}":.35}),
                (.128,.050,.057,one(f"calf_{side}")),
                (.157,.049,.056,one(f"calf_{side}")),
            )],"Boots",n=24)
        union_start = len(vertices)
        faces, slots = fuse_weighted_surface(vertices,faces,weights,slots,
            {list(colors).index(key) for key in ("Peel","Top","Trousers")})
        shell = BVHTree.FromPolygons(vertices,[face for face in faces if face[0] >= union_start])
        kd = KDTree(len(vertices)-union_start)
        for index in range(union_start,len(vertices)):
            kd.insert(vertices[index],index)
        kd.balance()
        strap = []
        for step in range(13):
            t = step/12
            x,z = -.16+.29*t,1.041+.375*t
            row = []
            for side in (-1,1):
                ray = Vector((x+.022*side,-.46,z-.015*side))
                hit, _, _, _ = shell.ray_cast(ray,Vector((0,1,0)),.8)
                if hit is not None:
                    _, index, _ = kd.find(hit)
                    row.append((hit+Vector((0,-.014,0)),weights[index]))
            if len(row) == 2:
                strap.append(row)
        strip = len(vertices)
        for row in strap:
            for point, weight in row:
                vertices.append(point)
                weights.append(weight)
        for index in range(len(strap)-1):
            start = strip + index*2
            faces.append((start,start+1,start+3,start+2))
            slots.append(list(colors).index("Webbing"))
        # Compact the custom mesh after discarding the hidden humanoid surfaces.
        used = sorted({v for face in faces for v in face})
        remap = {old: new for new,old in enumerate(used)}
        faces = [tuple(remap[v] for v in face) for face in faces]
        vertices = [vertices[v] for v in used]
        weights = [weights[v] for v in used]
    mesh=bpy.data.meshes.new("Player_"+name)
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    obj=bpy.data.objects.new(mesh.name,mesh)
    bpy.context.collection.objects.link(obj)
    for mat in materials:
        mesh.materials.append(mat)
    for polygon,slot in zip(mesh.polygons,slots):
        polygon.material_index=slot
        polygon.use_smooth=peels or len(polygon.vertices)==4
    groups={b.name:obj.vertex_groups.new(name=b.name) for b in rig.data.bones}
    for index,values in enumerate(weights):
        for key,value in values.items():
            groups[key].add([index],value,"REPLACE")
    obj.parent=rig
    obj.modifiers.new("Skin","ARMATURE").object=rig
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(island_margin=.006,area_weight=.6)
    bpy.ops.object.mode_set(mode="OBJECT")
    return obj


def aim_bone(bone, target):
    """Rotate a posed bone in armature space without moving its head."""
    rotation = (bone.tail - bone.head).rotation_difference(target - bone.head)
    pivot = Matrix.Translation(bone.head)
    bone.matrix = pivot @ rotation.to_matrix().to_4x4() @ pivot.inverted() @ bone.matrix
    bpy.context.view_layer.update()


def seat_arms(bones, frame):
    for side, sign in (("l", 1), ("r", -1)):
        upper = bones[f"upperarm_{side}"]
        lower = bones[f"lowerarm_{side}"]
        knee = bones[f"calf_{side}"].head
        wrist = knee + Vector((.015*sign, .045, .09))
        reach = wrist - upper.head
        length = reach.length
        direction = reach.normalized()
        a, b = upper.bone.length, lower.bone.length
        along = (a*a - b*b + length*length)/(2*length)
        bend = Vector((.3*sign, 0, -1))
        bend = (bend - bend.dot(direction)*direction).normalized()
        elbow = upper.head + direction*along + bend*math.sqrt(max(0, a*a - along*along))
        aim_bone(upper, elbow)
        aim_bone(lower, wrist)
        for bone in (upper, lower):
            bone.keyframe_insert("rotation_quaternion", frame=frame, group=bone.name)


def add_pose_review(rig):
    """Author static pose checkpoints without baking them into the skeletal FBXs."""
    scene = bpy.context.scene
    poses = (
        (1, "Rest", {}),
        (15, "Walk contact", {"thigh_l": -26, "thigh_r": 23, "calf_r": 21,
                             "upperarm_l": 16, "upperarm_r": -18}),
        (30, "Run stride", {"thigh_l": -51, "thigh_r": 39, "calf_l": 24,
                           "calf_r": 66, "upperarm_l": 31, "upperarm_r": -29,
                           "lowerarm_l": -63, "lowerarm_r": -68}),
        (45, "Seated", {"thigh_l": -83, "thigh_r": -83, "calf_l": 93,
                       "calf_r": 93, "upperarm_l": -24, "upperarm_r": -24,
                       "lowerarm_l": -52, "lowerarm_r": -52}),
        (60, "Tool grip", {"upperarm_r": -24, "lowerarm_r": -65}),
    )
    for frame, label, angles in poses:
        scene.timeline_markers.new(label, frame=frame)
        for bone in rig.pose.bones:
            bone.rotation_mode = "QUATERNION"
            axis = bone.bone.matrix_local.to_quaternion().inverted() @ Vector((1, 0, 0))
            angle = angles.get(bone.name, 0)
            if frame == 60 and bone.name.startswith(tuple(f"{digit}_" for digit in FINGERS)) and bone.name.endswith("_r"):
                axis = Vector((1, 0, 0))
                angle = -28 if bone.name.startswith("thumb_") else -42
            bone.rotation_quaternion = Quaternion(axis, math.radians(angle))
            bone.keyframe_insert(data_path="rotation_quaternion", frame=frame, group=bone.name)
    rig.animation_data.action.name = "Workshop_PoseReview"
    scene.frame_end = poses[-1][0]
    scene.frame_set(1)


def add_workshop_actions(rig):
    """Author in-place crouch and seat loops in meters at 30 fps."""
    scene = bpy.context.scene
    bones = rig.pose.bones
    for name, frames in (("CrouchIdle", 61), ("CrouchWalk", 33), ("Seated", 61), ("SeatedBuggy", 61)):
        rig.animation_data_create().action = None
        scene.frame_start, scene.frame_end = 1, frames
        for frame in range(1, frames + 1):
            t = math.tau * (frame - 1) / (frames - 1)
            angles = {"spine_01": 24, "spine_02": 7, "neck_01": -22}
            if name in ("Seated","SeatedBuggy"):
                angles.update(spine_01=-8, spine_02=4 + math.sin(t), neck_01=4)
            for side, step in (("l", 0), ("r", math.pi)):
                stride = math.cos(t + step)
                lift = max(0, math.sin(t + step))
                if name == "CrouchWalk":
                    thigh, calf = -78 + stride * 10 - lift * 10, 150 + lift * 10
                    shoulder, elbow = -14 - stride * 12, -46
                elif name == "SeatedBuggy":
                    # Low open seat: thighs level, shins stretched forward to pedals at floor height.
                    thigh, calf = -96, 12
                    shoulder, elbow = -24, -52
                elif name == "Seated":
                    thigh, calf = -83, 93
                    shoulder, elbow = -24, -52
                else:
                    thigh, calf = -78 + math.sin(t) * 1.5, 150
                    shoulder, elbow = -16, -42
                for joint, angle in (("thigh", thigh), ("calf", calf), ("foot", -thigh-calf),
                                     ("upperarm", shoulder), ("lowerarm", elbow)):
                    angles[joint + "_" + side] = angle
            for bone in bones:
                bone.rotation_mode = "QUATERNION"
                axis = bone.bone.matrix_local.to_quaternion().inverted() @ Vector((1, 0, 0))
                bone.rotation_quaternion = Quaternion(axis, math.radians(angles.get(bone.name, 0)))
                bone.keyframe_insert("rotation_quaternion", frame=frame, group=bone.name)
            pelvis = bones["pelvis"]
            pelvis.location = (0, 0, 0)
            bpy.context.view_layer.update()
            if name in ("Seated","SeatedBuggy"):
                seat_arms(bones, frame)
                offset = Vector((0, 0, -.04))
            else:
                # Keep the lower ankle at its standing height. The other foot
                # clears the ground during the swing.
                ankle = min(bones["foot_l"].head.z, bones["foot_r"].head.z)
                offset = Vector((0, .09, .09 - ankle))
            pelvis.location = pelvis.bone.matrix_local.to_quaternion().inverted() @ offset
            pelvis.keyframe_insert("location", frame=frame, group=pelvis.name)
        action = rig.animation_data.action
        action.name = "Workshop_" + name
        action.use_fake_user = True
        # Unreal expects centimeter translations. Only pelvis translation
        # changes, so scale its location keys for the animation-only FBX.
        channelbag = action.layers[0].strips[0].channelbag(rig.animation_data.action_slot)
        location_curves = [c for c in channelbag.fcurves if c.data_path == pelvis.path_from_id("location")]
        for curve in location_curves:
            for key in curve.keyframe_points:
                key.co.y *= 100
                key.handle_left.y *= 100
                key.handle_right.y *= 100
        rig.data.transform(Matrix.Scale(100, 4))
        scene.unit_settings.scale_length = .01
        bpy.ops.object.select_all(action="DESELECT")
        rig.select_set(True)
        bpy.context.view_layer.objects.active = rig
        scene.frame_set(1)
        bpy.ops.export_scene.fbx(filepath=str(EXPORT/(action.name+".fbx")), use_selection=True,
                                 object_types={"ARMATURE"}, axis_forward="-Y", axis_up="Z",
                                 add_leaf_bones=False, bake_anim=True, bake_anim_use_nla_strips=False,
                                 bake_anim_use_all_actions=False, bake_anim_simplify_factor=0)
        for curve in location_curves:
            for key in curve.keyframe_points:
                key.co.y *= .01
                key.handle_left.y *= .01
                key.handle_right.y *= .01
        rig.data.transform(Matrix.Scale(.01, 4))
        scene.unit_settings.scale_length = 1
    rig.animation_data_clear()
    for bone in bones:
        bone.location = (0, 0, 0)
        bone.rotation_quaternion = (1, 0, 0, 0)


def main():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    bpy.context.scene.render.fps=30
    SOURCE.mkdir(parents=True,exist_ok=True)
    EXPORT.mkdir(parents=True,exist_ok=True)
    rig=make_rig()
    models=[model(rig,v) for v in BASES]
    # UE retargets local translations in centimeters. Bake that conversion
    # into mesh and bone coordinates instead of an FBX armature node scale.
    bpy.context.scene.unit_settings.scale_length = .01
    for obj in [rig, *models]:
        obj.data.transform(Matrix.Scale(100, 4))
    bpy.context.view_layer.update()
    for obj in models:
        bpy.ops.object.select_all(action="DESELECT")
        rig.select_set(True)
        obj.select_set(True)
        bpy.context.view_layer.objects.active=rig
        bpy.ops.export_scene.fbx(filepath=str(EXPORT/(obj.name+".fbx")),use_selection=True,
                                 axis_forward="-Y",axis_up="Z",add_leaf_bones=False,
                                 bake_anim=False,mesh_smooth_type="FACE")
    for obj in [rig, *models]:
        obj.data.transform(Matrix.Scale(.01, 4))
    bpy.context.scene.unit_settings.scale_length = 1
    bpy.context.view_layer.update()
    add_workshop_actions(rig)
    add_pose_review(rig)
    preview = models[-1]
    for obj in models:
        obj.hide_set(obj != preview)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active=preview
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == "VIEW_3D":
                view = area.spaces.active
                view.shading.color_type = "MATERIAL"
                view.overlay.show_floor = False
                view.region_3d.view_distance = 2.9
                view.region_3d.view_location = (0, 0, .92)
                view.region_3d.view_rotation = Euler((math.radians(84), 0, math.radians(-15))).to_quaternion()
    bpy.context.preferences.filepaths.save_version=0
    bpy.ops.wm.save_as_mainfile(filepath=str(SOURCE/"player_bases.blend"),compress=True)


if __name__=="__main__":
    main()


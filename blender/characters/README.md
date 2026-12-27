# Player character bases

Peels is an original walking banana with asymmetric peel curls, an expressive
face, a harvest satchel and teal workwear. The Blender file opens
with Peels visible. Use `blender/scripts/import_peels.py` with the legacy FBX
importer to share Workshop's skeleton and in-place motion library. Review head
clearance in each vehicle before treating the outfit as finished.

The fruit, upper arms and legs are fused through the shoulder and hip joints.
The generator transfers and blends weights across those seams and assigns
the saved color palette to the imported Unreal slots. The separate strap
follows the front surface. Seated folds still need sculpting and weight polish.

Trail, Field and Workshop are original character blockouts. They share one rest
skeleton and use separate material slots for skin, hair, upper clothing, trousers,
boots and eyes. Use the Outliner to show one mesh at a time. They overlap because they share
the same skeleton.

The meshes use meters, face Blender -Y and have the root at ground level. The FBX
files carry the rig and weights for one mesh each. Import each as a Skeletal Mesh
and verify the bounds and rest orientation in Unreal before assigning animations.
Although the rig uses familiar bone names, the hierarchy and rest transforms need
retargeting to the active game skeleton. The shared rig has three deform bones for
each finger and thumb, with blended vertex weights at the knuckles. Elbows, knees,
and the finger silhouettes still need review against the final gameplay poses.

Workshop has a fitted work jacket with pocket flaps, narrow reflective tabs, a
zipper pull and a waistband. The lower face and separated fingers are modeled.

Regenerate using Blender 5.3.1 from a temporary working directory. Supply an absolute
path to the script and the generator will find the repository and write the assets.

```powershell
& 'C:/Program Files/Blender Foundation/Blender 5.3/blender.exe' -b --factory-startup --python-exit-code 1 -P '<repository>/blender/scripts/player_bases.py'
```

The material colors are placeholders for defining skin and outfit choices.

Use the Blender timeline markers at frames 1, 15, 30, 45 and 60 to inspect Workshop
at rest, at walk contact, in a run stride, seated and gripping a tool. The poses are a deformation
preview and are excluded from the skeletal FBXs. The Unreal Workshop preview is
imported by `blender/scripts/import_workshop.py`. Exported mesh and bone
coordinates are baked in centimeters. Keeping a 100× armature node scale
produced an incorrect bind pose and collapsed the animated body in Unreal.

All three FBXs include the 53-bone rig with three independently weighted joints
per finger and thumb. After importing Workshop, run
`blender/scripts/retarget_workshop.py` in Unreal Editor with IKRig enabled.
This generates idle, forward walk, forward jog, punch and tool swing previews.
After a bone hierarchy change, regenerate the preview mesh and skeleton together
before retargeting. Overwriting the earlier skeleton left missing finger tracks.

The generator also writes `Workshop_CrouchIdle.fbx`, `Workshop_CrouchWalk.fbx`
and `Workshop_Seated.fbx`. Import them as animation only on the existing
Workshop skeleton. All three are in place at 30 fps, with stationary root
transforms and matching loop endpoints. The crouch clips hold the lower ankle
at standing height, and the seated pelvis targets 90 cm above the root. Check
foot planting and hand contact against the actual vehicle seats in Unreal.

## Next Workshop art pass

Use the current rig and motion set to validate an original workwear character
with a distinct silhouette. Give Workshop a stocky upper body, a fitted canvas
jacket over a visible shirt cuff, straight work trousers and a defined heel
and toe on each boot. Break up the symmetry with a chest pocket and a folded
tape-measure pouch. Shape the head with a broader jaw, distinct cheek planes,
eyelids, ears and a short swept hairline. Keep the hands large enough to read
around a steering wheel and tools without enlarging them beyond the body proportions.

Replace the loose limb lofts with continuous meshes across the shoulders, elbows,
knees and wrists. Build edge loops around flexion points and use a reference
grip pose to check that the fingers close without pinching. Model heavy collar,
cuff, pocket and sole edges where they change the silhouette. Bake small seams,
stitching, fabric creases and boot tread into normal and roughness maps from
original high-poly sculpts. Author neutral canvas and denim in base color and
keep the outfit color regions maskable for alternate skins. Leave grime light
enough to preserve material variation in outdoor daylight.

Review full body, face and hands from several angles in Blender before import.
In Unreal, check the face under daylight and the outfit at gameplay camera
distance. Verify shoulder, knee and finger deformation in jog, crouch, seat
and tool-grip poses, including contact with the wheel and tools.

## Peels skin textures

The skin textures are baked from a photographed banana scan (see `CREDITS.md`). Neither the scan nor the baked maps are in the repository. To rebuild them, put the Megascans "Banana" files in `assets-private/megascans-banana/`, crop and rotate a clean patch of the base color to `skin_tile.png`, run `blender/scripts/peels_textures.py` against `player_bases.blend`, and then run `blender/scripts/import_peels.py` in Unreal. Without them Peels falls back to a missing-texture material.

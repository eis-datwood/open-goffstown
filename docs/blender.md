# Blender guide

Everything modeled in Blender lives in this repository, with its Blender source. This guide is for anyone adding to it, human or tool. Read it before you save a file.

## Where things live

```
blender/
  library/                  shared parts: walls, roofs, windows, doors, details
    <part>.blend            one file per family, e.g. window-double-hung.blend
  houses/
    <number>-<street>/      e.g. 62-alene-lane
      house.blend           the house, assembled from library parts
      house.json            parameters: footprint source, look, which parts, hand-made exceptions
      README.md             what is modeled, what is inferred, open questions
  scripts/                  Blender Python: generator, exporter, shared helpers (run headless)
  exports/
    library/<part>.fbx      exported library parts
    houses/<number>-<street>/<object>.fbx   one file per mesh Unreal needs

src/OpenGoffstown/Content/OpenGoffstown/
  Buildings/<number>-<street>/              imported house meshes (.uasset, from blender/exports)
  Materials/Architecture/                   shared materials used by every house
```

- The `.blend` file and the scripts are the source of truth. Exports are generated from them and committed, so the game can be rebuilt without Blender.
- `.blend`, `.fbx` and `.glb` are Git LFS files (see `.gitattributes`). Run `git lfs install` once.
- Blender backups (`*.blend1`, `*.blend@`) and caches are ignored.

## Rules

1. **Everything that matters is saved in the repo.** Work done through a live Blender session (for example an MCP server) must end as a saved `.blend` in the right folder, plus a script in `blender/scripts/` if it was generated. Do not leave work only in an open session.
2. **Units:** metric, 1 Blender unit is 1 meter. Real-world dimensions from the survey data. Export with scale 100 so Unreal gets centimeters.
3. **Axes:** model with the front of a house facing -Y in Blender, origin on the ground at the center of the footprint. Apply transforms before export (scale 1, rotation 0).
4. **Moving parts are separate objects** (doors, garage doors, operable windows) with their origin and pivot on the hinge. Name them `Door_Front`, `Door_Garage_1`, `Window_Kitchen_1`: the game binds interactions by name. Light switches and fixtures are empties named `Switch_<room>` and `Light_<room>`.
5. **Names:** objects `Part_Detail` in English, no spaces, no "Cube.001". Materials are named for the shared Unreal material they map to (`M_Siding_Vinyl`, `M_Roof_Shingle`, `M_Trim_Painted`, `M_Window_Glass`), never per-house. Colors come from the look table through the material instance, not from baked textures.
6. **Geometry for the engine:** one UV set, no overlapping unwrap on lightmapped parts, closed collision-friendly shapes. Separate invisible collision meshes named `UCX_<object>` for doors and stairs.
7. **Sources and provenance.** Model from survey data and descriptions. Street-level photos, assessor photos and listing photos are private references: they never go in the repository or in a texture. Only colors and features go in `gis/house-looks.csv`. Only original work and assets whose license allows redistribution go in `blender/`. Anything third-party is credited in `CREDITS.md`.
8. **Scripts are deterministic** and run headless: `blender -b <file.blend> -P blender/scripts/<script>.py`. Blender 5.3 is the reference version.

## How a house gets into the game

1. Model or generate it in `blender/houses/<slug>/house.blend` from library parts and `house.json`.
2. Run the exporter script. FBX files appear in `blender/exports/houses/<slug>/`.
3. Import them into `src/OpenGoffstown/Content/OpenGoffstown/Buildings/<slug>/` with the Unreal import commandlet (added with the first house). Meshes are Nanite static meshes.
4. Materials are the shared ones in `Materials/Architecture/`.
5. The house actor places it from the GIS coordinates and hooks interactions to the named objects.
6. Compare it with the procedural exterior it replaces, then remove the procedural entry from `gis/colonials.py` in the same change.

## Fitting a house to the ground (lessons from 62 Alene Lane)

The GIS terrain is a 1 m landscape grid from a survey that predates some construction (62 Alene Lane's garage and basement were dug after it). A house modeled below the terrain will be buried in the game. Do this, in this order:

1. **Measure before modeling.** Run `AleneExcavate -Audit` (see `AleneExcavateCommandlet.h`) on the map to list what blocks a car or stands above the ground patch, and read the natural ground height around the footprint from `Natural()` in the commandlet. Do not assume the Blender zero equals the terrain: at 62 Alene Lane the ground under the porch is 0.3 to 0.7 m below it. Porch footings, posts and steps must reach the real ground.
2. **Never cut the landscape heightfield with rectangles.** It is a 1 m grid, so a cut straddles walls and leaves grass wedges inside the building. A rectangle plus a ramp also leaves long crevices in lawn that has nothing to do with the house. This was tried and rejected.
3. **Replace the ground locally instead.** The commandlet builds a separate ground patch: a grid with lines through the wall faces, no ground inside the walls, the natural height everywhere else, and a smooth dip only where the real site is excavated (the garage doors). The landscape under the patch is sunk out of sight, and driveway meshes follow the patch. Preview the patch in Blender (`-Obj=<file>`) beside `house.blend` before applying it. Do not change the ground anywhere the real photos show a plain lawn meeting the foundation.
4. **Restore the map before re-running.** `AleneTown.umap` is local and git-ignored. Keep a copy of the clean map, restore it, and run the tool once. Running it twice stacks edits.
5. **Driveway and ground meshes are made of huge triangles** (over 100 m). Moving a few of their vertices leaves the rest at the old height, which you can still walk on. Split their triangles to about a metre where the ground changes, then lower them. Heights read with `GetHeightAtLocation` default to the collision data, so use `EHeightfieldSource::Editor` to read the rendered heights.
6. **Check the real site photos for the transition.** The garage side of 62 Alene Lane has terraced retaining walls, timber steps and a boulder. A plain slope is a placeholder for those.

## Exporting to Unreal (lessons)

- **Scale:** export the FBX with Blender's defaults (no `apply_scale_options`, no `global_scale`) and axes `-Y` forward, `Z` up. A scale option that looks right gave a mesh 100 times too small, which showed as the whole house missing. After every import, check the mesh bounds are in centimeters (a 15 m house is about 1500 wide).
- **Origin:** shift the root before export so the origin is the front door threshold at ground level, the anchor the game uses (`APilotHome`). The actor turns the mesh 180 degrees because Unreal flips Y.
- **Moving parts:** export each one as its own mesh (the garage doors are `SM_House62_Garage1` and `2`). The game binds them by name and gives them collision only while closed.
- **Colors:** Unreal's sun washes out the Blender preview values. The import script scales base colors (about 55 percent) for Unreal.

## Packaging (lessons)

- **Close the game before packaging.** If `OpenGoffstown.exe` is running, the archive step cannot overwrite the binary, retries, and then still reports "Package check passed" with a stale executable beside new content. After `tools/package.ps1`, compare the staged build in `src/OpenGoffstown/Saved/StagedBuilds/Windows` with `dist/client/Windows` (file hashes) before telling anyone which build was tested.
- Re-run `-run=AleneExcavate` only on a restored map, then package. The map change is not in git, so the tool is the record.

## Playable character review

- Keep Blender sources in meters. Bake centimeters into mesh vertices and bone translations for skeletal FBX export. Export the armature with unit scale. An FBX can import at the correct standing height while its animated bones collapse if the retargeter strips an armature scale.
- Compare the character's **effective in-game height** against the existing bodies, including their component scale, capsule floor offset, eye height and seat clearance. A correctly sized FBX can still look oversized after placement.
- Export material colors through Principled Base Color. Verify the imported slots and colors in Unreal daylight with a rendered frame.
- Retarget to a skeleton with the actual exported hierarchy. Reimport into a fresh skeleton when bone topology changes. Check Unreal's compile warnings for incompatible mannequin Control Rig nodes.
- Make locomotion and attacks in place when the movement capsule owns world translation. Strip the armature parent and motion root tracks before setting root lock. Play a jog with the capsule stationary and sample the animated root and pelvis. Then run under a low obstruction and into a wall to verify the body follows collision.
- Verify crouch idle, crouch walk, stand-up clearance, seat entry and exit, driver and passenger poses before making a replacement available in the outfit cycle. Inspect the vehicle code's actor visibility as well as the animation state. Verify solo and network seats using the actual vehicle and check a packaged capture of the animated body.
- Keep the body fit independent of the vehicle camera anchor. Fit each cabin separately and verify the active clip after possession. Unreal can clear a single-node animation instance while leaving its mode set, so check that the clip is advancing and inspect actual head and wrist positions.
- Confirm character identity and readability in daylight at gameplay distance. Review face anatomy, hands, garment silhouette, shoulder fit, footwear and material response up close. Treat basic blockouts as prototypes until those checks pass.
- Aim for a polished stylized game character with readable facial anatomy, expressive poses, layered garments, material variation and a recognizable silhouette. Review the full-body preview and portraits on a lit studio backdrop. For longer or loose clothing, author secondary motion, collision and a lower-cost fallback. Test movement, tools and vehicle seats before equipping it in a playable build.

- Review the silhouette at the third-person camera distance and the face in a close preview. Give each original character a distinct head shape, hairstyle and outfit silhouette.
- Build clothing thickness, seams and folds where they affect the silhouette. Use shared material slots for swappable cosmetics. Check skin, fabric and hardware in Unreal daylight.
- For skin or peel that continues onto a limb, join the surfaces through the shoulder and hip. Blend weights locally across the joint and inspect bent poses for gaps, pinching or weights leaking onto nearby wrists.
- Before replacing the mannequin, review shoulder, elbow, hip and knee bends, foot contact, hand grips and seated poses. Verify every base and its starter outfit through the same animation set.
- Keep a separate Blender preview open during character review if the house scene has unsaved work.

## Review checklist for a pull request

- The `.blend`, `house.json` and README are present and the export matches the `.blend` (re-run the exporter).
- Objects are named and pivoted as above, units are right, the house sits at its footprint.
- The ground was measured, not assumed, and the house sits on it (see Fitting a house to the ground).
- No photos, no personal data, no unlicensed assets.

# Open Goffstown • Project plan

## Town woodland and forest floor

Beech wind deformation is disabled to keep tree height stable. For a Development build regression check, use `-WoodlandCheck` with the reference view below and repeat with `-CheckBeechWind` added to restore the original wind. Compare the eight WoodsStill and WoodsWind captures in Saved/Screenshots for canopy movement against the utility pole.

The central Alene Lane map and all cells in gis/tiles.csv use the municipal Vegetation polygons. New beech trees, saplings and Greenleaf shrubs are deterministic estimates. Density drops beyond 30 m from mapped roads. A feathered mask blends tiled forest mulch over the existing turf. The reference view is in tile 1,0 at X=57883 Y=-12422 Z=4067 yaw=-33.

After processing terrain and trees, set PYTHONPATH to Local/gislibs and run `python gis/woodland.py --all` or pass one cell such as `1,0`. After terrain imports or rebuilding the central grass material, run UnrealEditor-Cmd with the project and `-run=AleneTerrain -ForestFloors -NullRHI -unattended -nop4`, then repeat with `-Verify`. This updates ground materials and masks without rebuilding landscape geometry. Refresh mesh references with `-run=AuroraMaterial -CookListOnly` after changing the selection. Use `tools/package.ps1 -Fast` for local tests. Packaging checks the placement tables and mask assets.

Compare the approach from Range Road with and without `-NoWoodland`, which disables extra plants only. Measure streaming hitches on the same drive, check entrances and sight lines, and inspect the 120 m shrub and 200 m sapling cutoffs on Low. Extra plants have no collision. Existing tree collision stays unchanged.

## 1 Tibbetts Hill Rd

A modeled house (`blender/houses/1-tibbetts-hill-rd`, read its README) placed from `Colonials.inc` as a streamed-tile house. Its corner site is built in game code by `PlaceSite` in `ColonialHouse.cpp` from `SiteProps.inc` (wall chunks, hedge, fence panels, hydrant, bollard, stop sign, boulders, a draped mulch strip), with trees from `SiteTrees.inc`. The carport paving is a ground-draped mesh from the `paving=` feature. Third-party scans live in the git-ignored `Content/Utility` and are imported with `blender/scripts/import_*.py`. Check in play: the wall, hedge and fence follow the slope, the mulch edge fades into the lawn, the paving meets the driveway without a step, the boulders sit where `/pos` put them, and `/pos` copies the position to the clipboard.

## Giving items and spawning vehicles

In solo play or as the host, use `/give [player] item` for inventory and `/spawn [player] vehicle-or-item` for a new nearby vehicle or pickup. Omit the name to target yourself. Vehicles are `q5`, `buggy`, and `bike`. Items are `hammer`, `bat`, `flashlight`, `ladder`, and `blower`. The target must be on foot outside events. Spawn searches nearby ground and can fail in crowded areas.

Run `tools/test-supplies.ps1` and `tools/test-travel.ps1` after an editor build. In a listen session check that a guest receives the named grant, both players see a new drivable vehicle, and guest requests are rejected.

## Streamed power lines

The seven terrain cells now cover 505 pole and streetlight locations and 435 inferred wire spans. Run `tools/test-power.ps1` after an editor build to cycle through terrain cells and check supports and span groups across seams. Drive south from Alene Lane, follow the transmission clearing, then visit Mountain View. Check pole clearance, wire sag and tower continuity on the way back. See `gis/README.md` for regeneration.

## Address teleport

Press M in AleneTown and check the full-screen map: drag to pan, wheel to zoom, Space to recenter, street names past mid zoom, mailbox tooltips when hovering, and Esc or M to close. Regenerate the sheets with `gis/minimap.py`.

Open chat on foot outside an event. Type `/tp 1 ti` and check that Tibbetts Hill Rd is highlighted above Tirrell Hill Rd. Up and Down change the selection, Tab fills the command and Enter travels. Use `/tp mms` to face the main entrance at Mountain View Middle School. The host can prefix a destination with a connected player's full name, including spaces. Other players can only move themselves.

Run `tools/test-travel.ps1` after building the editor. In a listen session also test a guest requesting the school from Alene, host moving that guest back, and a guest trying to move the host. Check that only the requested player moves and can walk immediately, and that occupied arrival spots, vehicles, ladders and active events are handled safely.

## Server events (paintball prototype)

Host a LAN game. With everyone on foot, open Escape > Server events > Paintball > Start Paintball. Two or more players are assigned alternately to Red and Blue. Red starts in the driveway at 62 Alene Lane and Blue at 54. Bases are about 121 m apart. The server checks ground, obstacles and teammate spacing before moving anyone. A tagged player returns to their own driveway with five seconds of immunity, a pulsing team glow and a countdown. Protected hits award no points and do not restart the timer. Check both team starts and returns with multiple players and occupied parking spots. Use the primary action (default left click) to score one point per opposing hit. Friendly hits do nothing. The first team to five wins. The server checks aim, obstructions, range and cadence. Hold Interact (default right mouse) for the scope. The wheel selects 2x, 4x or 8x. Mouse sensitivity scales inversely with magnification. Release to restore the prior view. Shots travel at 160 m/s with 32 percent gravity, unlimited ammunition and a default 180 m flight budget. A short tracer follows the last 8 ms of flight. The server checks each segment against scenery and player capsules before awarding points. Tune SpeedMeters, PaintballGoal, RangeMeters and ShotInterval in DefaultGame.ini before starting the server.

Paintball impacts project a red or blue splatter on surfaces that receive decals, including friendly hits without points. Paint stays bright for four seconds and fades over two. Each client keeps at most 128 marks and clears them at round end. Marks are cosmetic and may be missed under packet loss. Rebuild splatter with the AuroraMaterial commandlet using -PaintOnly and the pulsing emissive character overlay with -ShieldOnly. Check close walls, pavement, moving players and cancellation in a rendered game.

The top-center scoreboard shows both team totals, the target and a YOU label on your team throughout play. Late arrivals see the score and a waiting message. The winning score remains for six seconds. Test at 1280 by 720 on both players and check the package for M_PaintSplatter.uasset.

Only the listen host has the window. One event runs at a time. Late arrivals wait on foot until the next round. Normal primary actions, pickups and boarding are suspended. The temporary marker replaces the held visual without changing the bag. Winning, host cancellation or losing the last member of a team clears the overlay and restores normal play.

The Classic M4 uses two arm targets over the current locomotion pose. The private Fab source and Unreal import stay out of Git. With the Fab download present, run UnrealEditor-Cmd on the project with -run=pythonscript -script=<absolute path to tools/import_classic_m4.py> -EnablePlugins=PythonScriptPlugin -unattended -nop4 -nullrhi -nosound. Check SM_ClassicM4 and the three materials in the package.

Inactive multiplayer windows request at most 60 percent screen resolution and 45 FPS while unfocused. Focus restores the prior settings. Compare foreground and background frame times with two local clients at the same resolution. Run tools/test-paintball.ps1 -Rendered to capture two Peels players and check delayed scoring, paint expiration and cleanup.

### Extending the system

1. Move the first mode out of AGoffEvents into a server-owned rule object when adding the second. Keep the replicated game state responsible for event ID, phase, teams, objectives, score and result. Populate the host window from a registry of cooked data assets. Each definition chooses a rule class, player limits, team starts, temporary loadout, house access by stable house ID, lighting preset and victory conditions.
2. Let trusted Blueprint rules handle round start, interaction, tag, objective, timeout, departure and finish on the server. Validate assets and spawn points before changing the world. Track prior values for every override. Restore them once on every ending path, including abort and travel. Replicate current overrides for joiners. Keep event items separate from persistent inventory.
3. Check the M4 grip on each rig during idle, walking, running, crouch and extreme aim. Refine finger curls and hit feedback. Decide on elimination, respawns and spawn protection after playtesting.
4. Add a replicated town clock with daylight, dusk and night presets controlling sun, sky, exposure and street lighting. Test indoor visibility and return to the previous clock after an event. Flashlight tag uses beam visibility and line of sight. Manhunt needs a hiding countdown and hunter roles. Capture the Flag needs bases, carrier state, drops and returns.

Run tools/test-paintball.ps1 with the default rules and a built editor. Also test the window at 720p, blocked shots, friendly fire, rapid clicks, crouching, late join, disconnect, cancellation, repeat rounds and inventory restoration with a lit flashlight.

## Time of day

Midnight Mission to Mountainview (Escape > Server events): everyone on foot, the clock jumps to 0000, every player gets a flashlight and all are moved to the 62 Alene driveway. Cancelling restores the earlier clock. Three `AGoffBear` characters (private False Bear pack, Blender walk loop from `blender/scripts/false_bear.py`, import with `tools/import_false_bear.py`) hunt the nearest player on foot by sweeping ahead and veering, with no navmesh. Contact sends the player back to the driveway. Reaching `MountainviewSpot` (config, currently the 54 Alene driveway as a placeholder) ends the round. Finish removes the bears and puts players back at their start transforms. Tune `BearCount`, `MountainviewSpot` and the bear speed and watch for bears stuck on fences. `AGoffEvents::ClockHours` (replicated, negative means unset) is set by the host with `/timeset HHMM`. `ApplyClock` moves the map directional light along a noon-high arc, sets the sky light, adds a runtime moon light (not the atmosphere sun, so the sky stays dark) and an unbound post process volume that lowers exposure at night. The clock does not advance by itself and street and house lights are not tied to it yet. Check the night look in play and tune the moon strength and exposure bias.

## Leaf blower

A private model (`blender/scripts/leaf_blower.py` scales it to 85 cm with the grip at the origin and the nozzle on +X; `tools/import_leaf_blower.py` imports it to `PrivateBlower`) is the inventory item `blower`, a toggle like the flashlight (it reuses `bTorch`, cleared when the held item changes or the blower is dropped). A `APickup` hangs on the garage back wall at frame X 480 (ladder is at 700). `AWalker::TickBlower` on the server pushes characters (`AddImpulse`) and simulating props inside a cone 5.2 m long. The source texture is a product photo with the maker's name and logos baked in, so check that before publishing a release with it. Still to check in play: the third person hand orientation, the garage position along the wall, and how the push feels on a client.

## Ladder

A Quixel Megascans ladder (private import in `PrivateLadder`, made by `tools/import_ladder.py`) hangs on the back wall of the 62 Alene garage as a pickup. The server places it (`AWalker::PlaceLadder`): it traces from the eye, leans the ladder at 75 degrees against the surface hit, finds the ground by tracing down, and stacks full-size 258 cm mesh segments up to 13 m so the top reaches 70 cm above the top edge of the wall (found by tracing up the wall). Climbing is flying movement along the foot to top line (`AWalker::Tick`), with the capsule held 46 cm off the ladder. At the top the server looks for a surface past the end (a roof or ledge) and steps the player onto it. Still to check in play: the garage position, net correction while climbing as a client, and roof-edge landings on each house.

## Sport bike prototype

The bike art is the Split Studios motorcycle from Fab (CC BY, private import in `PrivateSplitBike`, made with `blender/scripts/split_bike.py` and `tools/import_split_bike.py`); the body and two wheels are separate meshes and the wheels spin. Boarding reach is 190 cm for the bike and 440 cm for cars. Two single-seat bikes park beside the Q5 in the driveway at 62 Alene. Mount from either side. The bike uses a scaled Chaos buggy rig with four hidden suspension contacts for arcade stability and two visible wheels. The target is 2.5 times the buggy's flat-road maximum. Rollover below an up-vector Z of 0.3 ejects the rider with capped momentum, a capsule launch and a timed mesh tumble. The bike and rider recover independently. Test each outfit and check remote riders before release.

In a fresh AleneTown editor game run `-benchmark -fps=60 -seconds=44 -ExecCmds=GoffTestBike` and repeat with `-BuggyBaseline`. Compare BikeRun speeds before the forced roll at second 38 and check BikeRider visibility, height and dismount. Add `-BikePhoto` for a parked pose capture.

## Preferred player name

Open Settings from the main menu or Escape. Save name stores the nickname under [Player] in %LOCALAPPDATA%/OpenGoffstown/Preferences/settings.ini outside the install folder and requests a live rename. The server can refuse a banned name. The saved preference takes priority over the launcher name on later starts. With neither set, the game generates PlayerNNNN.

Use 1 to 20 ASCII letters, digits, underscores or hyphens. Spaces become underscores. The limit matches Unreal login parsing. Run tools/test-player-name.ps1 for an isolated save and restart check. Verify the field at 720p and check name tags and chat from another client after renaming.

## Multiplayer and navigation (in testing)

AleneTown has a north-up minimap with nearby players. Escape > Move minimap opens a placement preview. Click to save or Escape to cancel. The HUD section of settings.ini stores MapX and MapY in ten-thousandths of the available width and height so the position survives resolution changes. Test placement on foot and in vehicles at 720p and after restarting. Run `python gis/minimap.py` after rebuilding town-local.json to refresh the compiled road and building spans. Enter opens session chat, Enter sends and Escape cancels. Type / and Tab to complete /treecollision on or off. The alias /treecollison also works. Only the local host can change the session-wide setting. Collision starts enabled. The server limits messages to 160 characters and one per 750 ms.

From the repo root run `tools/test-multiplayer.ps1` after the editor build. It launches a local listen server and joined client with 60 ms simulated lag and 2% packet loss, moves a host-occupied Q5 using physics velocity, and checks for stale moves or unowned RPCs. Compare the RideNet host and guest coordinates after the passenger exits and check chat delivery on both. The script also checks reboarding, the stationary BlenderShell floor, forest collision changes and movement at speed. Repeat manually with latency and packet loss, then walk, reboard and exit on both sides. Check chase motion while the host drives and verify the arrow follows the correct pawn.

## First playable milestone

Page Up and mouse wheel up move the third-person follow camera closer. Page Down and mouse wheel down move it farther away. The walking arm is bounded to 1.8–4.6 m and the vehicle arm to 4.5–9.5 m. Keep the vehicle zoom separate from the seat and forced rollover views. First-person walking retains scroll-wheel inventory selection.

### Playable characters and skins

Peels is a walking banana with asymmetric peel curls. He uses the shared Workshop rig, in-place clips and seated poses. Verify stem clearance in each vehicle and refine the fruit surface and clothing in the art pass.

Character opens from the main menu, pause menu or K. Selecting a portrait shows the full-body preview, equips the outfit and saves its stable ID in the local preferences file. Apply the choice on spawn, reconnect and while seated. Vehicles keep the walker attached even if the current outfit has no seated model. Unlocks and acquisition are still planned.

The Character screen uses a teal studio backdrop. Escape dismisses the menu and discards unapplied settings. During key rebinding, Escape cancels the pending binding first. The art target is original, polished stylized characters with distinct silhouettes, expressive faces, authored garment detail and secondary cloth motion where it suits the outfit.

Keep the seated mesh offset separate from the eye anchor. The Q5 and buggy need different vertical and fore-aft offsets. Check the roof, door, outer cage and steering wheel from an outside view as well as the driving view.

Workshop is available as a preview in the existing outfit cycle. It plays its retargeted idle, walk, jog, fall and attack sequences directly. Build a Workshop locomotion graph with directional blending and its own foot IK before treating the preview as production-ready.

Workshop has authored crouch idle, crouch walk and seated clips. Run `tools/test-rollover.ps1 -Workshop` to check pose selection and camera recovery. Review fit against the Q5 and the buggy in both views, including when a remote player is in the seat.

Keep Workshop's retargeted clips in place. CharacterMovement moves the collision capsule. Strip animation tracks from the FBX armature parent and the motion root because Unreal's root lock alone only covers the top joint. Run the packaged development client with `-WorkshopPreview -WorkshopRunCheck` to sample root and pelvis offsets during the jog.

Workshop has a fitted work jacket, modeled pockets, trim and articulated fingers. Its skeletal preview imports at 179.93 cm through `blender/scripts/import_workshop.py`. Bake centimeters into the FBX bone coordinates before retargeting and capture an animated frame in Unreal. Checking asset bounds alone missed a collapsed animated pose.

- [ ] Build three original, stylized adult base models in Blender with different silhouettes. Share a deform skeleton and material slot names so bodies can reuse animation and compatible cosmetics. Save the Blender source, generator and skeletal FBX exports. Use MCP for live review when available.
- [ ] Import the bases into Unreal and retarget the existing mannequin animation set. Verify idle, walking, running, crouching, jumping, landing, punches and tool swings. Check ragdoll recovery, held-item alignment and seated driver and passenger poses. Add clips or adjust poses where the existing assets leave gaps.
- [ ] Replace the mannequin outfit cycle with a character picker and cosmetic inventory. Give base models and skins stable IDs. Keep gameplay collision and movement consistent across body choices. Persist the equipped look and have the server validate ownership and replicate the equipped IDs. Start with a free outfit for each body and one earnable outfit to verify acquisition and equipping.
- [ ] Check solo play, a listen host and a joined client. Verify that cosmetics survive reconnects, unowned items cannot be equipped, and a missing cosmetic falls back to the starter outfit.

Regenerate utility pole materials with the AuroraMaterial commandlet and `-PolesOnly` after importing the five texture sets. Packaging checks the pole shaders and cooked textures.

A player can walk the full length of Alene Lane in Goffstown, NH, recognize the houses and road grades, then join another player on the same street. Start with the road, its connecting junctions, all directly facing lots and enough surrounding terrain to frame the view. Confirm the boundary on the town map before cutting tiles.

Use Windows x64 as the first test platform. Revisit hosting OS, player count, minimum GPU and distribution channel after measuring the pilot.

## One world, two ways to play

- **Explore locally** starts a standalone world from installed content. No sign-in, tile service or available server should be required. Store settings and last local position in SaveGame.
- **Join server** connects to a configured host. The dedicated server decides spawns, movement validation and shared state. Replicate players and changing objects. Ship static geometry with the game and cook collision for the server. Keep local saves separate from shared progress.
- **Connection failure** returns to a menu with Retry and Explore locally. Explain incompatible builds before retrying. Test an unreachable server, interrupted session and incompatible map revision.

Use C++ for the targets, connection lifecycle and reusable replicated classes. Use Blueprint subclasses for the walker, menus, interaction design and building variants. Move expensive loops into native code when profiling supports it. See [Epic's mixed workflow](https://dev.epicgames.com/documentation/unreal-engine/class-creation-basics-in-unreal-engine).

## Alene Lane work order

Work through these six passes in order. Compare each visual pass at the northern entrance, side junction and turnaround in the same daylight. Save dated screenshots in the changelog.

1. **Asphalt and gravel shoulders** (first pass reviewed). Darken the washed-out pavement, add aggregate variation and separate the rough gravel verge. Check glare from street height.
2. **Smooth road boundaries** (first pass reviewed). Remove the visible grid steps around curves, intersections and the turnaround. Check the edges for gaps and collision seams.
3. **Grass, dirt and rock** (first pass reviewed). Replace the checkerboard with terrain materials blended by slope and ground cover. Inspect transitions at the shoulders.
4. **House footprints and driveways** (local AleneTown preview). Check municipal outlines and driveway grades against imagery. Refine building heights and rooflines.
5. **Trees and vegetation** (local AleneTown preview). Check the generated woodland against imagery and inspect junction sightlines. Replace temporary tree meshes before final art review.
6. **First-person walking** (driveway and stairs tested in Play). Add Enhanced Input, mouse look, walking, running, gravity and collision. Start at Building 6040 in AleneTown. Walk the driveway and the full street offline at human eye height. Test the character against a doorway and a step before setting dimensions for the house kit.
7. **Enterable houses** (Building 6040 prototype tested with two editor players). Pilot Building 6040 with an operable front door, a walkable floor, interior walls and lighting. Cut a matching opening in the exterior mesh and its collision. Walk in from the driveway, explore and exit without clipping or getting stuck. Test shared door state with two players. Reuse the approach across the neighborhood.

Known pilot corrections: Building 6040 has a two-car garage under the front stairs and landing, where the model shows solid stone. Replace the stone base with the garage and its doors, then recheck the door and landing heights.

Reference dimensions for 62 Alene Lane from the town assessor's building record (physical data only): a 1994 two-story colonial with vinyl siding, gable roof and asphalt shingles, 3 bedrooms and 2.5 baths. The main block is 34 ft wide by 24 ft deep (10.4 by 7.3 m) with a full-width open front porch 5 ft deep (1.5 m). A one-story wing 14 by 22 ft (4.3 by 6.7 m) sits on the west side, with the 500 sq ft garage under it and part of the main block. The back deck is 12 by 12 ft, and the second floor overhangs the back by 2 ft. The current prototype is 7.2 m wide by 14 m deep, so its proportions need to be refit before the interior is reused for other houses.

Keep hand-authored interiors and entrances separate from generated footprints so GIS updates preserve them. Use original layouts fitted to the exterior unless authorized floor plans are available. The municipal outlines establish exterior geometry only.

## Graphics and controls

Open Settings > Graphics from the main menu or press Escape during play, including from a vehicle. The driver releases throttle and steering and applies the handbrake while the menu is open. The simulation continues.

| Preset | Render scale | Draw distance | Frame limit |
|---|---|---|---|
| Low | 60% | 300 m | 30 FPS |
| Medium | 75% | 600 m | Unlimited |
| High | 90% | 1200 m | Unlimited |
| Full | 100% | Unlimited | Unlimited |

Start with Low on a laptop. Adjusting a row selects Custom. Apply and save keeps a custom mix available when switching between presets. The Draw distance slider (100 m to 1500 m, or Unlimited) sets the cull distance of trees and of meshes in streamed terrain tiles, except the very large ones such as the ground, and also sets Unreal view distance quality. Game simulation and collision remain unchanged.

Graphics and control preferences share %LOCALAPPDATA%/OpenGoffstown/Preferences/settings.ini. On first run the game imports Saved/Goff/settings.ini if it is still available. The launcher can remove legacy preferences before the new game runs, so back them up before updating from 0.1.1.

## Supporting work and validation

### Game loop and packaging after pass 6

- [ ] Controls (first pass written, untested): left click interacts with what the crosshair points at, V switches between first and third person. Move both bindings into the Controls settings with the invert toggle. Replace the blocky avatar with a proper character mesh.
- [ ] **Deformable world spike (decide before adding tiles).** The Landscape cannot be dug at runtime, so digging and basements need a different terrain. Build a small test map with a diggable patch and two players. Compare a voxel plugin that replicates edits against Geometry Script dynamic meshes, and Chaos Destruction for buildings. Check each against 5.8, frame time, a server-owned edit log, saving and streaming. Do not add the temporary basement collision exception until the spike settles the terrain.
- [ ] Rebuild the 62 Alene Lane interior to match the real plan. Stack three stair runs (basement, main, finished attic) in one shaft, with the basement stairs behind a door. Add an unfinished basement with a door to the garage, a master bedroom at the top of the stairs with its own bath, and a pony wall between the kitchen and the vaulted family room. The generated landscape blocks anything below grade, so the basement and garage need a Landscape hole or a collision exception inside the footprint.
- [ ] Add an **Invert mouse Y** toggle under Controls. Default it to off and save each player's choice locally. Apply it to mouse pitch only.

- [ ] Finish tile unlocks and save them with shared progress. The boundary in `MapFeatures.cpp` uses single sheets with a 180 m draw distance and independent collision boxes. Unlocking a neighbor removes the shared wall. Verify crossings in multiplayer.
- [x] Keep the 14 original Alene Lane mailboxes and add numbered posts for 395 other residential site numbers in the current seven levels. Follow the [mailbox expansion checklist](../gis/README.md#neighborhood-mailboxes) for each new area. Shared parcels use estimated frontage groups. Confirm these groups and the driveway-only placement on Locust Hill during field review.
- [x] Model the Mountain View exterior across both school tiles with shared masonry, gabled classroom and service wings and a glazed entrance gallery. Keep trim out of the collision mesh.
- [x] Include municipal parking and pedestrian paths in streamed tiles. Test the approach into the main school parking aisle and preserve the three mapped islands. Check estimated striping against current site references before treating it as surveyed.
- [x] Extend the local AleneTown preview to Mountain View Middle School. Six streamed neighbors share the pilot grid. See gis/README.md for the manifest and the route check.
- [ ] Profile asynchronous crossings on low settings and a joined client. Compare landscape LOD seams and frame times before scaling beyond the school. Owner confirmed clearance for the packaged game on 2026-12-30.
- [x] Whole-town tiles (123 cells from `gis/town_cells.py`), painted road lines and town-wide mailboxes (see the 2026-12-31 changelog). Pilot AleneTown still has no road lines.
- [ ] Water gameplay. Swimming movement and swim, tread and float animations for the character rigs (Blender), a water volume query from the `Water` meshes, wake and splash effects, boats that float at the surface level and fishing (fish by body of water, depth from `depth.npy`). Water is data-driven from `gis/water.py`.
- [ ] Prepare the pipeline for more tiles. Parameterize tile size, origin and output folder in the GIS scripts. Add a tile manifest, one folder per tile and a World Partition map. Replace the hand-traced roads with a repeatable source, and make house builders read data keyed by address.
- [ ] Save a World Partition map as `/Game/OpenGoffstown/Maps/Goffstown`. Set the game, editor and server defaults to it. Enable One File Per Actor and add a safe Player Start.
- [ ] Connect the existing walker and game mode to Explore locally and Join server menu choices.
- [ ] Package the Game and Server targets using the same 5.8.4 source build. Test on a clean machine with networking disabled, then connect two clients to a separate host. Verify movement in both directions and recovery after disconnect.

### Survey reference

- [ ] Follow the [GIS workflow](../gis/README.md). Compare bare-earth elevation, road centerlines, building footprints, aerial imagery and LiDAR capture dates. Identify missing coverage explicitly. Parcel lines alone cannot establish house outlines.
- [ ] Pick one permanent origin for the town. Proposed local axes are X east, Y south, Z up. For metric coordinates subtract the origin, invert northing and multiply by 100 for Unreal centimeters. Check the transform with three non-collinear known points plus a measured road distance and elevation difference.
- [ ] Record residual errors and set tolerances based on source resolution. Reject mirrored, shifted or vertically misaligned layers before detailing. Retain a shared grid and overlapping edge samples for adjacent landscapes.

### Street accuracy checks

- [ ] Import terrain and fit road splines to actual grades. Check pavement width, shoulders, drainage, intersections, driveway slopes and walkable collision.
- [ ] Block out every visible house using footprint, orientation, eave and ridge estimates. Compare rooflines, setbacks, garage placement, siding and porch shapes against permitted street-level references. Mark inferred features and omit personal details.
- [ ] Build modular exterior pieces and refine distinctive houses individually. Use seeded PCG for vegetation with road and building exclusions. Preserve hand-placed landmarks on separate Data Layers.
- [ ] Capture repeatable street views at the entrance, midpoint and far end. Compare silhouettes and sightlines against dated references. Publish in-game views in the [changelog](changelog/index.md).

### Expansion checks

- [ ] Walk the route offline and online. Check spawning, ground contact, visible seams, missing assets and server collision. Reimport one changed source and verify manual edits survive.
- [ ] Profile frame time, memory, download size, server tick time and traffic. Evaluate Nanite for detailed static meshes, Lumen for lighting and HLODs for distant blocks against measured budgets.
- [ ] Add a neighboring tile using the same origin. Cross the boundary with two players moving apart and back together. Verify streaming, roads and terrain before expanding farther.

### Characters, items and interaction

- [x] Server-owned inventory (replicated list and held item), pickups placed in 62 Alene Lane, hotbar and focus label, tools that swing and break props, glass and house pieces. Bare hands punch.
- [ ] Crouch pose. The engine's crouch animations belong to the Mover plugin's skeleton, not the Third Person template skeleton the project uses. Retarget or make the skeletons compatible in the editor, then add a crouch state to a project-owned Animation Blueprint. Until then crouching only lowers the camera and capsule.
- [ ] Item sockets and swing. Tune hand attach rotation per item and replace the procedural wrist arc with proper tool swing animations.
- [ ] Persist destruction on the server so late joiners and restarts see the same world. Repair or respawn rules.
- [ ] Replace synthesized placeholder sounds with recorded cues per material.
- [ ] Foliage. Evaluate the engine's Procedural Vegetation Editor and PCG (Experimental in 5.8) with free Nanite packs from Fab. Check each license, then generate species-matched trees from the GIS tree points with seeded PCG and building exclusions.
- [ ] 62 Alene Lane interior: attic stairs and rooms are in. Basement and garage stay blocked on the grading and terrain-hole work above. Correct the ground-floor and second-floor room layout against the owner's description.

### Vehicles (stage 1, local)
- The silver 2019 Q5 replaces the sports car in the driveway at 62 Alene Lane. The template chassis and physics asset still drive the vehicle. The model, wheel positions, camera, lamps and tuning are specific to the SUV. See [Blender vehicle sources](../blender/vehicles/q5/README.md).
- Checked in a standalone headless drive on AleneTown. Still to check with two players. The body contours, five-spoke wheels and lighting details follow the supplied SQ5 reference views. Confirm the exact Q5 trim, then refine the collision hull and cabin.
- Done: `AGoffCar` (Chaos Vehicles, Epic's off-road car copied from the Vehicle template to `Content/Vehicles/OffroadCar`). Right click near it to enter; WASD, Space handbrake, H lights, F or right click to exit. Parked on Alene Lane by the 62 mailbox.
- Run `tools/test-rollover.ps1` after building the editor. It runs the editor-only `GoffTestRollover` command in three fresh AleneTown sessions. Each checks the final camera relative to the chassis before a flip, while inverted, after recovery, in chase view and back in the seat. The second flip tests automatic righting. A final 30 cm step with pitch and roll checks that the chase camera stays level and moves less than 60% of the chassis rise after 80 ms. The chase pivot follows height more slowly than horizontal movement and resets during rollovers and teleports. A joined remote client still needs a separate check.
- Q5 camera regression check in AleneTown. In solo play the driver possesses the car. On a listen host, remote client or passenger seat the walker owns the view. With the default V binding, cycle twice while parked and again while driving. Check the wheel stays at the bottom of the screen, the chase view shows the whole car and the camera returns to its starting position. Exit in both views and check walking, then check rollover recovery. The Q5 eye is at (22, -37, 136) cm relative to the chassis. The chase arm extends 650 cm with the pivot above the roof. Check the paint in direct sunlight as well as shade.
- Open: handling and wheel tuning (values are first guesses), horn and engine sound, hitting and breaking props, damage, multiplayer prediction (needs Chaos physics prediction settings and a two-player test), a period-correct car model.
- Open (vehicles): a visible driver. Needs a sitting animation retargeted to the project's mannequin skeleton (same editor-side retargeting step as the crouch pose), then show the driver in the seat and hide the walking body. Not started.


### Releases and multiplayer
- Done: `VERSION` file drives the build version. Join sends version and name; servers refuse mismatches and banned names or IPs. Admin commands (help, list, kick, ban, banip, unban, bans, say, stop) on the headless server console and the `~` console of a host. Players can be punched down for about two seconds, never killed. Main menu, pause menu, settings with key rebinding, LAN host and a LAN server list (UDP broadcast on port 7778), join by ip:port, credits.
- Done: this engine distribution cannot build a dedicated server target, so the "server" is the same client build run headless (`-nullrhi -goffserver`).
- Done: gamepad controls for walking, driving and the menu (fixed layout, see the changelog) and a hold-to-show player list (Tab or Back/View, rebindable). Untested with hardware so far. Chat needs a keyboard, and controller bindings other than the player list are not yet configurable.
- Done: networked driving. The driver is not the car's controller. The walker rides on the car, sends pedal and wheel input, and the server owns the physics. Chaos physics prediction was tried and removed because it diverged.
- [x] Package and validate Windows builds with `tools/package.ps1`. Generate complete release packs with `tools/goff_release.py`. Exclude Saved folders, logs and debug files.
- [x] Launcher 1.1.0 candidate indexes large Unreal archives by content and reuses matching blocks at any offset. Other files keep 4 MiB blocks. Keep the Python and C# boundary rules in sync. Existing manifests remain readable. The Python fallback and launcher 1.0.0 only match at fixed positions.
- [x] Replay the 0.1.2 build over loopback. Starting at 0.1.1 took 141.8 MB in 57 requests versus 1,590.4 MB originally. Starting at 0.1.0 took 146.8 MB. Fresh installation took 1,697.3 MB. Repeat checks downloaded zero pack bytes. The largest file needs about 1.54 GB of temporary space during replacement. Allow additional free space for installation.
- [ ] Before publishing, test Velopack self-update from installed 1.0.0 on a disposable Windows account, then repeat the game upgrade against GitHub. Publish the launcher first. Legacy launcher 1.0.0 may remove saves under the installation folder. Back them up before using it.
- [ ] For each candidate prepare a separate folder with `python tools/goff_release.py --dry-run --client dist/client --out Local/candidate`. Run `python tools/test_updates.py dist/launcher-publish/GoffLauncher.exe Local/candidate Local/previous` after building the launcher. Supply additional prior standalone pack directories as needed. Compare request count, bytes, time and disk space. Use a fresh output directory because pack generation clears it.
- Open: clean-machine test of a packaged build; code-sign the launcher; two-player tests of punching and kicks; server config file (port, name, max players); persistent destruction on the server; check licenses in `CREDITS.md` before each public release. Epic's vehicle and mannequin content is committed with the project: decide before the repository is made public-facing.

### Foliage at town scale
- Done: the three tree meshes are Nanite. The woodland draws as one instanced batch per species from `gis/trees.py`, and hand-placed yard trees plant into the same batches (`AForest::Plant`).
- Open, in order: (1) trunk collision proxies instead of triangle collision on every instance; (2) build the instance lists offline and load them without a ground trace per tree; (3) split the town into World Partition cells so only nearby trees load; (4) PCG or the Procedural Vegetation Editor for more species and understory; (5) test Nanite foliage on a few trees once its status in 5.8 is confirmed.

### Architecture pipeline: Blender and Unreal
Decision: Blender is the tool for architectural modeling, Unreal assembles the town and makes it playable. Blender 5.3 is installed on the dev machine.

| Blender | Unreal Engine |
|---|---|
| House exteriors and interiors | Geographic placement from GIS |
| Roofs, siding, trim, windows, door frames | Terrain and landscaping |
| Porches, decks, stairs, architectural detail | Interactive doors and windows, light switches, lighting |
| UV mapping | Materials, weather, collision and gameplay |

Three levels of detail per house:
1. Background houses: generated GIS shells (what the town has now).
2. Detailed houses: Blender-modeled exteriors. Until a house gets one, its procedural `AColonialHouse` exterior (driven by `gis/colonials.py` and `gis/house-looks.csv`) stays in the game.
3. Enterable houses: Blender-modeled exteriors and interiors with Unreal interactions. The 62 Alene Lane prototype (Building 6040) is first.

Working rules:
- A modular library in Blender: walls (clapboard, vinyl, brick, drywall), roofs (gable, hip, dormer, shingle), windows (double-hung, bay, casement), doors (exterior, interior, sliding, garage), details (shutters, gutters, foundations, railings, chimneys). Houses are assembled from it so modeling work is reused.
- Keep the GIS footprint, orientation and the look table as the input. A Blender Python generator reads them, so a house is parameters plus hand-made exceptions. Run it headless (`blender -b -P`) so a build is repeatable.
- Real units: 1 Blender unit is 1 meter, exported at 100 for Unreal centimeters. Doors, windows and anything that moves are separate objects with their pivot on the hinge, named so Unreal can bind interactions by name.
- Sources (`.blend`, generator scripts) live in the repository; `.blend` and `.fbx` are already Git LFS types. Exported meshes import through a commandlet like the other assets, as Nanite static meshes. Materials are shared Unreal materials, not per-house.
- Reference photos stay private. Only colors and features go in `gis/house-looks.csv`.

Repository layout (details and rules in [blender.md](blender.md)):
- `blender/library/` shared parts, `blender/houses/<number>-<street>/` one folder per house (`house.blend`, `house.json`, `README.md`), `blender/scripts/` headless Blender Python, `blender/exports/` generated FBX files committed so the game rebuilds without Blender.
- `src/OpenGoffstown/Content/OpenGoffstown/Buildings/<number>-<street>/` imported house meshes, `Materials/Architecture/` shared materials.
- The `.blend` and the scripts are the source of truth. Work done through a live Blender session (including an MCP server driven by any LLM) must be saved into these folders. `.blend`, `.fbx` and `.glb` are Git LFS files.

Order of work:
1. Model Building 6040 to real dimensions in Blender.
2. Separate the moving parts (doors) and import into Unreal.
3. Apply shared materials, connect the existing door and light switch interactions.
4. Place it from the GIS coordinates and compare it with the current procedural version.
5. Measure the time per house, then decide how many procedural exteriors to replace and in what order. Do not remove the procedural houses until their replacement is in.

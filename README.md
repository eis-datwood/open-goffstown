# Open Goffstown

Explore Goffstown, New Hampshire, starting on Alene Lane. The goal is a downloadable game that works independently and can join a shared world.

[Project plan](docs/plan.md) · [Changelog](docs/changelog/index.md) · [GIS workflow](gis/README.md) · [Blender guide](docs/blender.md)

## The whole town

The game covers all of Goffstown, New Hampshire: about 12 km by 11 km, 123 one-kilometre map tiles, roughly 6,500 buildings, every public road with painted lines, power lines and mailboxes at nearly 5,000 addresses. Terrain comes from USGS lidar and the footprints from the town's own GIS. Tiles stream in around you as you move. The map below shows the roads (white) and buildings (orange) in the game.

![Roads and buildings across all of Goffstown](docs/images/town-map.png)

## Open the project on Windows

1. Install Git LFS, Unreal Engine **5.8.4** and Visual Studio with Game development with C++, the Windows SDK and the **.NET Framework 4.8 SDK** individual component. Unreal's SwarmInterface checks for the .NET Framework SDK even with Unreal's bundled .NET runtime. Run `git lfs install` once and `git lfs pull` after cloning.
2. From the repository root in PowerShell, adjust the engine path if needed and build the editor module.

```powershell
$ue = 'C:\UnrealEngine\UE_5.8'
$project = (Resolve-Path 'src/OpenGoffstown/OpenGoffstown.uproject').Path
& "$ue\Engine\Build\BatchFiles\Build.bat" OpenGoffstownEditor Win64 Development "-Project=$project" -WaitMutex
& "$ue\Engine\Binaries\Win64\UnrealEditor.exe" $project
```

3. Use Play with **Play Standalone** for a local smoke test. For a multiplayer preview choose **Play As Client** with two players. The editor starts a dedicated server for that session.

The project opens `/Game/OpenGoffstown/Maps/AleneHomes`, a pilot landscape with real elevation data and preliminary pavement, driveways and 15 house shells. Select PlayerStart in the Outliner and press F in the viewport to find the street entrance. The terrain-only version remains available as AleneLane.

## Repository guide

### First-person controls

Press Play and click the viewport. Use WASD and the mouse, hold left Shift to run and press Space to jump. Escape ends the editor session.

For the first enterable house, open `/Game/OpenGoffstown/LocalGIS/AleneTown` on a machine with the local GIS preview. Start at the default Player Start. Turn left from the driveway toward the steps, approach the blue door and press **E**. Step clear of the threshold to close the door. Look at the gold switch just inside the entry and press **E** to toggle the lights.

Building 6040 changes from a shell to a two-story prototype during Play. Its layout is original. The shared AleneHomes map supports walking but retains its exterior shells.

| Path | Purpose |
| --- | --- |
| `src/OpenGoffstown/Source` | Shared C++ module and Game, Editor and Server targets |
| `src/OpenGoffstown/Config` | Project settings and default maps |
| `src/OpenGoffstown/Content/OpenGoffstown` | Maps, Blueprints, UI and environment art |
| `gis/` | Dataset register and instructions for preparing local inputs |
| `blender/` | Blender sources, generator scripts and exported meshes for architecture. See [docs/blender.md](docs/blender.md) |
| `docs/changelog/` | Add new entries at the top of `index.md` under the date. Store screenshots in `images/`. |
| `Local/` | Ignored personal notes and plans. Create Local/Ideas.md on fresh clones |
| `dist/` | Ignored packaged builds |

Use **OpenGoffstown** (Game) for players. It supports standalone play and joining a server. **OpenGoffstownServer** is the headless host. For dedicated builds follow [Epic's source build workflow](https://dev.epicgames.com/documentation/en-us/unreal-engine/setting-up-dedicated-servers-in-unreal-engine) with matching 5.8.4 sources. Build both targets from the same revision and cook the same world for both. Keep machine-specific engine registrations out of commits. The descriptor selects 5.8 and does not enforce the patch version.

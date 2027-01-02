# Working in this repository

Instructions for anyone, human or tool, changing this repository.

## Workflow: every change goes through a branch and a pull request

- Never commit or push directly to `main`. Start from an up-to-date `main` on a new branch. Ask the user before opening a pull request against `main`. Ask separately before merging it. Wait for explicit approval at each step.
- Branch names say what they are: `feature/<topic>`, `fix/<topic>`, `docs/<topic>`, `house/<number>-<street>`.
- One topic per branch. Do not force-push or rewrite history on `main`.
- Commit messages and pull request text describe the change and why. Do not add tool or author attribution lines (no `Co-Authored-By` trailers, no "generated with" lines) and do not name any AI tool.
- Run the build and the packaging check before opening a pull request that changes game code (see below).
- After a merge, switch back to `main`, pull, and branch again for the next piece of work.

## Privacy and licensing

- Reference photos of houses (assessor, street-level, listings) are private references. They never go in the repository or in a texture. Only colors and features go in `gis/house-looks.csv`.
- Owner names, sale prices, values and mailing addresses are never used. Only physical building data and street numbers.
- Do not commit personal details of the developer or players. Players are `PlayerNNNN` or a name they choose.
- Third-party packs are not redistributed here: they stay git-ignored (`assets-private/`, `Content/Utility/`, `Content/DZ_Assets/` and the other entries in `.gitignore`) and are credited in `CREDITS.md`. Check the license before adding anything new.
- The official town seal is not used without the town's permission.

## Layout

- `src/OpenGoffstown` the Unreal Engine 5.8 project (C++ modules `OpenGoffstown` and `GoffstownTools`).
- `gis/` data preparation scripts and the look table. `docs/` plan, changelog, guides.
- `blender/` Blender sources, scripts and exports. Read [docs/blender.md](docs/blender.md) before adding or changing anything there.
- `launcher/GoffLauncher` the C# launcher. `tools/` packaging and release scripts.

## Build and check

- When the user tests `dist/client/Windows/OpenGoffstown.exe`, rebuild with `tools/package.ps1` after the final code or asset import. Editor builds and imports leave the existing package unchanged. Verify the packaged assets in the IoStore listing and report which build was tested.
- For driving camera changes, test both `AGoffCar` (solo driver) and `AWalker` (network driver and passenger). Attach cameras to the spring arm socket, keep the chase probe clear of the vehicle and check the wheel from the actual seat. Toggle both ways while parked and moving, then exit and check walking. Check vehicle paint in Unreal daylight as well as the Blender preview. See `docs/plan.md` for the Q5 checks.

- Two ways to package. `tools/package.ps1` is the full compressed cook (about 16 minutes) and is the only build a release may use. `tools/package.ps1 -Fast` cooks incrementally and skips compression (about a minute) and is for testing changes before the user runs `dist/client/Windows/OpenGoffstown.exe`. Use `-Fast` for test rounds, run the full package before a release or when a `-Fast` build looks stale, and tell the user which one they are testing. Each run appends its mode and minutes to `Local/package-times.log`.
- A regenerated tile only shows in the package after all three steps: `python gis/tiles.py X,Y` (set `PYTHONPATH=Local/gislibs`), move that tile's `Tile_X_Y.umap`, `GroundColor_X_Y.uasset` and `GroundCover_X_Y.uasset` out of `Content/OpenGoffstown/LocalGIS`, then `UnrealEditor-Cmd.exe <uproject> -run=AleneTerrain -Town -TileX=X -TileY=Y` with and without `-Verify`. Use `/pos` in game to find the tile a problem is in.
- Editor build: `Build.bat OpenGoffstownEditor Win64 Development <path to OpenGoffstown.uproject> -WaitMutex -NoHotReload` (the editor must be closed for header changes).
- Package the game: `tools/package.ps1`. It fails if key assets are missing from the package.
- Headless asset step (materials, cook list, placeholder tree tags): `UnrealEditor-Cmd.exe <uproject> -run=AuroraMaterial -unattended -nop4 -AllowCommandletRendering`.
- Launcher: `tools/package-launcher.ps1`. Game release: `tools/goff_release.py` (needs the GitHub CLI). The version comes from `VERSION`. Publishing a release or a tag is announced to the owner first.

### Rollover regression

- After changing vehicle cameras, seat transforms, possession, or recovery, build the editor and run `tools/test-rollover.ps1` on a machine with AleneTown. Check all eleven samples for each of solo driver, listen host and passenger. The last two samples check camera bounce and horizon roll over a sudden rise, then Escape from the seat. Keep chase smoothing separate from the seat transform.
- Measure the final camera in chassis space. Resolve the eye from the vehicle seat after physics. A player capsule can rotate during a flip, leaving its local eye offset inside the chassis even after switching views. Keep controller yaw off while seated, including the outside recovery view. Preserve the requested perspective across recovery.
- Also check a joined client when available. Roll onto the roof, right the vehicle with R, switch to chase and back with V, then repeat with automatic recovery. Verify forward visibility over the wheel, a level horizon, correct seat side, and normal walking after exit.

## Blender background saves

- Use absolute project output paths. Run background saves with a temporary working directory as in `blender/scripts/q5.py`. When Blender cannot write its user cache on Windows, it can create garbled directory names containing `.thumbnails` in the working directory. Check for unexpected folders after a run. Never delete files based on their names or character set alone.

## Player preferences

- Keep graphics, controls and key bindings outside the installation in %LOCALAPPDATA%/OpenGoffstown/Preferences/settings.ini. Test persistence after restarting the game. Use an isolated preferences file when automating changes.
- Check Settings from both the main menu and Escape while driving. Test Low at 1280 by 720. Confirm the preset labels fit, Cancel discards edits and Apply and save changes live rendering.

## Game release checks

- Inspect the generated manifest before publication. Exclude runtime Saved folders, logs, crash dumps, local settings and debug symbols. Confirm the compiled version and manifest match VERSION.
- Test launcher updates only in an isolated install folder. Launcher 1.0.0 removes files missing from the new manifest. Keep player backups outside the install folder.

## Documents to keep current

Update `docs/plan.md` and the changelog in `docs/changelog/index.md` (newest first, dated) when behavior changes. Credits for any new asset go in `CREDITS.md`.

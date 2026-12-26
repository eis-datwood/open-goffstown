# Working in this repository

Instructions for anyone, human or tool, changing this repository.

## Workflow: every change goes through a branch and a pull request

- Never commit or push directly to `main`. Start every piece of work on a new branch from an up to date `main`, push the branch, open a pull request against `main`, and merge through the pull request.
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

- Editor build: `Build.bat OpenGoffstownEditor Win64 Development <path to OpenGoffstown.uproject> -WaitMutex -NoHotReload` (the editor must be closed for header changes).
- Package the game: `tools/package.ps1`. It fails if key assets are missing from the package.
- Headless asset step (materials, cook list, placeholder tree tags): `UnrealEditor-Cmd.exe <uproject> -run=AuroraMaterial -unattended -nop4 -AllowCommandletRendering`.
- Launcher: `tools/package-launcher.ps1`. Game release: `tools/goff_release.py` (needs the GitHub CLI). The version comes from `VERSION`. Publishing a release or a tag is announced to the owner first.

## Documents to keep current

Update `docs/plan.md` and the changelog in `docs/changelog/index.html` (newest first, dated) when behavior changes. Credits for any new asset go in `CREDITS.md`.

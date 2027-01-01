# Preparing Alene Lane

Begin with the [town GIS and street index](https://www.goffstownnh.gov/400/Maps), [NH GRANIT](https://granit.unh.edu/) and [USGS The National Map](https://apps.nationalmap.gov/downloader/). These are leads. Verify coverage, date, resolution and reuse terms for each layer.

1. Add one row per source to [sources.csv](sources.csv). Record the specific dataset URL and license, including attribution and rights for packaged derivatives. Keep uncertain material out of builds.
2. Keep original downloads unchanged in ignored `raw/<dataset>/<date>/`. Strip owner names, parcel contact details and other personal fields from working exports.
3. Use QGIS to save the pilot boundary and buffer, reproject to a common metric CRS and reconcile vertical datums. Check for feet versus meters. Record the chosen origin, CRS, transforms, tool versions and export settings alongside the source register before importing.
4. Export to ignored `processed/alene-lane/`. Use a 16-bit landscape heightmap with recorded elevation range and pixel spacing, plus projected vectors for centerlines and footprints. Keep identifiers stable across exports. Validate against control points before generating meshes.
5. Commit reproducible processing instructions and approved Unreal assets. Track external actor files with their map. Keep manual art adjustments separate from generated placements.

## Alene Lane pilot

### Neighborhood mailboxes

**Power lines**. After baking the terrain and building footprints for every cell in `tiles.csv`, run `python gis/poles.py` before regenerating mailboxes. This queries municipal layers 152, 154, 160 and 153 through `town.features`. Cached tile responses live under `gis/raw/power_X_Y`. Keep both generated tables (`Poles.inc` and `PoleWires.inc`) together. Locations within one metre share a support. Wires are inferred across tile boundaries between supports of the same kind up to 120 m apart, avoiding buildings and outbuildings. Standalone streetlights have no wires. Run `tools/test-power.ps1` after rebuilding the editor.

The separate steel line follows `Corridor.inc`. Extend its estimated centerline from vegetation gaps when adding coverage and update the tower streaming trigger in `MapFeatures.cpp` beyond cell (0,1). Tower spacing and alignment are visual estimates.

**When expanding the map**, use [neighborhood_mail.py](neighborhood_mail.py). The [school corridor workflow](#school-corridor) below includes the mailbox steps in build order.

1. Add cells to [tiles.csv](tiles.csv) and bake them first. The generator reads the pilot and every listed tile's `town-local.json` and `AleneLane.png`, the streamed tree tables, and the pilot tree, pole and mailbox tables. Run it for the whole map so buildings crossing a seam count once.
2. Run `python gis/neighborhood_mail.py` from the repository root. It writes [NeighborhoodMail.inc](../src/OpenGoffstown/Source/OpenGoffstown/NeighborhoodMail.inc) with site numbers, world XYZ in centimeters, yaw and street names. Include the regenerated table with the source changes. Keep raw responses local.
3. Review the change in address count, centerline gaps, driveway-only placements and omissions. Check new street names and residential use categories if houses appear to be missing. The script stops before replacing the table if a matched site has no clear position. Fix the matching or placement rule and rerun.
4. Rebuild the editor, import new levels and run [test-mailboxes.ps1](../tools/test-mailboxes.ps1). Expect grounded and expected counts to match with zero failures. This checks terrain height and unloading. Inspect shared frontages and driveway-only cases in game to verify the street side and number. Repackage with `./tools/package.ps1` to update the Windows client.

**Address teleport** uses these same two compiled mailbox tables. The neighborhood rows include the municipal street name and suffix. `TownTravel.cpp` builds the search list from the tables, even when a mailbox is unloaded or broken. Each stop starts two metres along the verge from the post and faces away from the road. The MMS entrance is a separate fixed stop. After expanding coverage, update the expected search count in `CheckTravel` (one per address plus the school), review prefix collisions and run [test-travel.ps1](../tools/test-travel.ps1).

**Alene Lane stays separate.** [mailboxes.py](mailboxes.py) regenerates only the pilot's `addresses.csv` and `Mailboxes.inc`, including the manual placement at 62. The neighborhood generator skips ALENE and checks for 14 original posts. If that street changes, update the pilot and its count check together.

**Data sources.** See `mail-parcels` and `mail-roads` in [sources.csv](sources.csv). Parcel layer 1 supplies site numbers, street names, use descriptions and parcel outlines. Planimetric layer 150 supplies named street centerlines. Request only these fields and geometry. The script caches responses by query bounds in `gis/raw/mail-*.json`. To refresh unchanged bounds, archive the corresponding cache files before rerunning. If ArcGIS reports a transfer limit, split the query or implement pagination before using the results.

The generator matches building centroids to residential parcels and deduplicates by street and site number. It prefers clear verges beside driveway mouths, then tries other frontage positions and a driveway fallback. Shared-parcel groupings are estimates. The December 2026 baseline was 395 generated posts plus 14 on Alene Lane across seven levels. One Locust Hill site used the driveway fallback.

### School corridor

The AleneTown level stays loaded at (0,0). Each line of tiles.csv adds one 1,008 m square east and south in integer grid coordinates. Neighbor maps contain local Landscape and collision meshes. Unreal applies the grid translation when streaming. A 400 m loading margin and a 600 m unloading margin reduce churn. The server considers every possessed player. Clients use local players. A wall opens only after the neighbor becomes visible. Tree transforms are in local centimeters and grouped by species into hierarchical instances. The HUD caches at most four map sheets.

Use the pilot terrain, processed Alene files, RoadSurface and licensed tree meshes on a local development machine. With Python 3.13, NumPy, Pillow, Rasterio and Shapely 2.2, run from the repository root in this order.

```powershell
python gis/tiles.py
python gis/stitch.py
python gis/minimap.py
python gis/neighborhood_mail.py
python gis/check_school.py
# Build OpenGoffstownEditor before running these commands.
./tools/import-tiles.ps1
./tools/test-mailboxes.ps1
./tools/test-school.ps1
```

Water depth: where NH DES surveyed contours exist (`all-bathymetry.json`, layer Bathymetry_Lakes/0) `water.py` interpolates them inside the water polygon, within 150 m of a contour; elsewhere it uses a shore-distance profile. `LAKE_DEPTHS` lists measured maxima for unsurveyed lakes.

Water: `water.py` reads unclipped River, Stream, Pond, Brook (layer 119) and Bridge polygons from the town service (cached as `raw/all-layerN.json`, pond levels in `raw/water-levels.json`). `tiles.py` carves the beds into each heightmap and writes `depth.npy` (centimetres). `municipal.py` adds the depth back to find the lidar surface, writes `Water` meshes (no collision, translucent `M_Water`) and `Bridge` decks, and keeps pavement off bridges.

Whole town: `python gis/town_cells.py` lists the cells that hold parcels or street centerlines. DEM coverage comes from four USGS 1 m tiles merged into `raw/terrain-town.tif` (x28y477, x28y478, x29y477, x29y478). Tiles whose heights fall outside 256 m either side of 100 m write `base.txt` (metres that heightmap value 32768 stands for); the scripts and the terrain importer honor it. `centerlines.py` adds layer 150 to older bakes, `python gis/tiles.py --meshes-only` regenerates meshes without re-baking, and `stitch.py N` skips the first N rows of tiles.csv. Road lines are painted by `municipal.py` from the Road and Centerline layers.

New areas need DEM coverage and complete ArcGIS responses. Add grid coordinates to tiles.csv, keeping north and west neighbors first for texture blending. The default bake collects geometry before computing shared roofs. Run stitch.py once after a fresh bake. The importer verifies existing maps and refuses to overwrite them. To regenerate, archive the affected generated Tile_X_Y.umap, GroundColor_X_Y.uasset and GroundCover_X_Y.uasset together outside Content. Leave the original AleneTown and unsuffixed assets in place. The project owner confirmed clearance for the cooked game on 2026-12-30. Keep raw data, editor assets and reference imagery local.

The streamed tile bake reads town parking polygons (138 paved, 140 unpaved) and pedestrian linework (142 sidewalk, 144 walkway). It uses estimated total widths of 1.5 m and 1.1 m respectively. Road and driveway collision takes priority over parking, then paths. These surfaces exclude tree placements. The minimap includes both parking types. The original AleneTown pilot is unchanged.

Lot 231 has illustrative paint based on the supplied aerial and street-level references. Stall counts, accessibility markings and the crossing are estimates. The paint and flush island edging have no collision. The lot footprint and islands use municipal geometry. No aerial image is baked into the game.

The route check erodes the paved union by 1.25 m, then finds a path on a one-meter grid into the main parking aisle. GoffTestSchool moves a standalone pawn in steps, waits for streaming and probes pavement and boundary collision. Manual driving and asynchronous multiplayer crossings remain separate checks. Roof heights are estimates. Building 2947 uses school.py for three gables, classroom windows, the entrance gallery and service-side details. The school is exterior only. Its two tiles share a procedural brick texture. Generate one tile before the other on first import so only one process creates M_SchoolBrick and T_SchoolBrick. Archive both material assets with the two maps if changing the brick pattern. The model uses the current municipal ring order. Recheck the facade edge assignments if that survey changes. In a standalone editor game, GoffSchoolPhoto preloads the campus and captures the entrance, rear, side and front at 11, 15, 19 and 23 seconds.

### Town footprint review

Open **Content → OpenGoffstown → LocalGIS → AleneTown** on the development machine. The editor uses the open level for Play. LocalGIS is ignored by Git. Only packaged game derivatives are cleared for distribution.

To reproduce, use a clean preview copy with the shared RoadSurface material and the GIS inputs below. Run roads.py, town.py, municipal.py and then `python gis/ground.py --town`. Use Shapely 2.2 with GEOS 3.10 or later for constrained triangulation. Run the editor command below with `-Town` instead of `-Roads`, once to generate and again with `-Verify`. The importer refuses to replace saved assets.

The preview clips features at the landscape edge. Building and outbuilding walls follow the town polygons. The gables, wall heights and deck heights are approximate. Decks are solid placeholders. Pavement boundaries are rounded to centimeters for physics. The surface follows the DEM with a 5 cm offset. Tree points near hard surfaces are filtered. Woodland uses seeded, low-detail trees with collision disabled. Check sightlines and grading at street level before treating these as final.

After generating houses.csv with roads.py, install Shapely 2 in the same Python environment and run `python gis/town.py`. The [town viewer](https://experience.arcgis.com/experience/5752f891453a4757b326c8c8323c8c94) uses vector tiles for some layers. The companion planimetric feature service provides queryable geometry. The script requests geometry and object IDs only and uses cached goff*.json files on repeat runs.

Open `processed/alene-lane/comparison.html` locally. Toggle layers to compare pilot outlines with municipal polygons. The CSV lists nearest center candidates and intersection area divided by union area. IDs can change when the town republishes data. The clipped town-local.json stores horizontal centimeters relative to the pilot origin. It contains no roof heights or terrain Z. Keep these working exports local.

### Road build

After generating the heightmap, run `python gis/roads.py` followed by `python gis/ground.py`. Rebuild the editor tools and add `-Roads` to the command below to verify AleneHomes, or use `-Roads` without `-Verify` to create that map when absent. AleneRoad remains the original comparison map. Each map is generated independently from the PNG.

Build in a clean staging project. The importer also creates GroundColor, GroundCover and RoadSurface under Environment/Terrain and refuses to overwrite existing assets. houses.py records 15 aerial roof approximations and estimated driveways. Microsoft Global ML Building Footprints tile 030233210 was consulted for comparison only. Heights and gables are placeholders.

The coordinates in roads.py are a manual trace of the 2025 NAIP crop in sources.csv. The image is excluded from the build. The northern and eastern connecting roads are short stubs. Check tree-covered segments, the estimated 7.3 m pavement width and 12 m turnaround radius against field measurements. The mesh sits 5 cm above the interpolated DEM. Splines and geometry share the same source points. Editing a spline in Unreal does not regenerate the mesh.

The saved pilot map uses a single Landscape in a standard level. World Partition is planned for the town map. To compare the saved collision heights against the PNG after generating the GIS outputs and building the editor, run from the repository root.

```powershell
$project = (Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
& 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe' $project -run=AleneTerrain -Verify -unattended -nop4 -AllowCommandletRendering
```

Omit `-Verify` only to create a missing pilot map. The importer refuses to overwrite an existing map.

Run from the repo root with Python 3.13 in PowerShell. Skip installation if Local/gislibs is populated.

```powershell
python -m pip install --target Local/gislibs numpy pillow rasterio pyproj pyshp
$env:PYTHONPATH = "Local/gislibs"
python gis/alene.py
```

The script downloads missing files from sources.csv and writes ignored outputs to `gis/processed/alene-lane/`. The pilot uses the USGS one-meter DEM and Census TIGER/Line roads. Confirm the vertical datum and compare the centerline to orthophotography before final placement.

- **Relief.png** shows shaded terrain with the Census road in red. North is up. Use for inspection only.
- **AleneLane.png** is a 16-bit grayscale Landscape heightmap. Import into an empty World Partition map at 100/100/100 scale, 63 quads per section, 2×2 sections per component and 8×8 components. Center the middle vertex on world XY zero. Set Z location to zero. Check that the junction appears north (negative Y) and the dead end south.
- **AleneLane.csv** contains road vertices in local centimeters with nearest-sample ground heights. These are reference points for fitting a spline. Confirm pavement edges and elevations before shaping terrain.

Pilot origin in NAD83 / UTM zone 19N (EPSG:26919) is E 290820.5 m, N 4768560.5 m, elevation 100 m in DEM units. X points east and Y south. The center pixel matches the origin horizontally within 1 mm of grid rounding. This describes grid alignment only. The encoded height is 32768 + 128 × (elevation in meters − 100). The exporter checks for missing cells, clipping, PNG round-trip error and road containment.




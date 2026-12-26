# Preparing Alene Lane

Begin with the [town GIS and street index](https://www.goffstownnh.gov/400/Maps), [NH GRANIT](https://granit.unh.edu/) and [USGS The National Map](https://apps.nationalmap.gov/downloader/). These are leads. Verify coverage, date, resolution and reuse terms for each layer.

1. Add one row per source to [sources.csv](sources.csv). Record the specific dataset URL and license, including attribution and rights for packaged derivatives. Keep uncertain material out of builds.
2. Keep original downloads unchanged in ignored `raw/<dataset>/<date>/`. Strip owner names, parcel contact details and other personal fields from working exports.
3. Use QGIS to save the pilot boundary and buffer, reproject to a common metric CRS and reconcile vertical datums. Check for feet versus meters. Record the chosen origin, CRS, transforms, tool versions and export settings alongside the source register before importing.
4. Export to ignored `processed/alene-lane/`. Use a 16-bit landscape heightmap with recorded elevation range and pixel spacing, plus projected vectors for centerlines and footprints. Keep identifiers stable across exports. Validate against control points before generating meshes.
5. Commit reproducible processing instructions and approved Unreal assets. Track external actor files with their map. Keep manual art adjustments separate from generated placements.

## Alene Lane pilot

### Town footprint review

Open **Content → OpenGoffstown → LocalGIS → AleneTown** on the development machine. The editor uses the open level for Play. The shared default remains AleneHomes. LocalGIS is ignored by Git. Exclude it from distributed builds pending reuse review.

To reproduce, use a clean preview copy with the shared RoadSurface material and the GIS inputs below. Run roads.py, town.py, municipal.py and then `python gis/ground.py --town`. Use Shapely 2.2 with GEOS 3.10 or later for constrained triangulation. Run the editor command below with `-Town` instead of `-Roads`, once to generate and again with `-Verify`. The importer refuses to replace saved assets.

The preview clips features at the landscape edge. Building and outbuilding walls follow the town polygons. The gables, wall heights and deck heights are approximate. Decks are solid placeholders. Pavement boundaries are rounded to centimeters for physics. The surface follows the DEM with a 5 cm offset. Tree points near hard surfaces are filtered. Woodland uses seeded, low-detail trees with collision disabled. Check sightlines and grading at street level before treating these as final.

After generating houses.csv with roads.py, install Shapely 2 in the same Python environment and run `python gis/town.py`. The [town viewer](https://experience.arcgis.com/experience/5752f891453a4757b326c8c8323c8c94) uses vector tiles for some layers. The companion planimetric feature service provides queryable geometry. The script requests geometry and object IDs only and uses cached goff*.json files on repeat runs.

Open `processed/alene-lane/comparison.html` locally. Toggle layers to compare pilot outlines with municipal polygons. The CSV lists nearest center candidates and intersection area divided by union area. IDs can change when the town republishes data. The clipped town-local.json stores horizontal centimeters relative to the pilot origin. It contains no roof heights or terrain Z. Use these outputs for local review pending confirmation of redistribution terms.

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




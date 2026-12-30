# Generate missing neighbor assets and verify every level against the GIS bake.
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
foreach ($Cell in Get-Content (Join-Path $Root 'gis/tiles.csv')) {
    $X,$Y = $Cell.Split(',')
    $Map = Join-Path $Root "src/OpenGoffstown/Content/OpenGoffstown/LocalGIS/Tile_${X}_$Y.umap"
    $Options = @('-run=AleneTerrain','-Town',"-TileX=$X","-TileY=$Y",'-Unattended','-NoP4','-AllowCommandletRendering','-NoSound','-stdout')
    if (!(Test-Path -LiteralPath $Map)) {
        & $Editor $Project @Options
        if ($LASTEXITCODE) { throw "Failed to create tile $Cell" }
    }
    & $Editor $Project @Options -Verify
    if ($LASTEXITCODE) { throw "Failed to verify tile $Cell" }
}

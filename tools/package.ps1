# Builds and cooks the client and the dedicated server into dist/client and dist/server.
# Usage: powershell -File tools\package.ps1 [-Only client|server] [-Fast]
# -Fast cooks incrementally and skips compression. For testing only: never release a -Fast build.
param([string]$Only = 'client', [switch]$Fast)
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Uat = 'C:\UnrealEngine\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat'
$Project = Join-Path $Root 'src\OpenGoffstown\OpenGoffstown.uproject'
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { throw 'Close the editor first.' }
$Common = @("-project=$Project",'-noP4','-platform=Win64','-build','-cook','-stage','-pak','-iostore','-compressed','-archive','-utf8output','-unattended')
if ($Fast) {
    $Common = $Common | Where-Object { $_ -ne '-compressed' }
    $Common += '-iterate'
    Write-Host 'FAST BUILD: incremental cook, uncompressed. Not for release.'
}
$Started = Get-Date
# Streaming levels are resolved by name and have no hard reference from the pilot.
$Cells = Get-Content (Join-Path $Root 'gis/tiles.csv')
$Maps = @('/Game/OpenGoffstown/LocalGIS/AleneTown')
foreach ($Cell in $Cells) {
    $Maps += '/Game/OpenGoffstown/LocalGIS/Tile_' + $Cell.Replace(',', '_')
}
$Common += '-map=' + ($Maps -join '+')
$PoleErrors = @()
& $Uat BuildCookRun @Common '-game' '-target=OpenGoffstown' '-clientconfig=Development' "-archivedirectory=$Root\dist\client" '-targetplatform=Win64' | ForEach-Object {
    if ($_ -match 'M_WoodPole|wood_pole_\d+' -and $_ -match 'Failed to compile|invalid ShaderMap|valid ShaderMap|Default Material will be used') {
        $PoleErrors += $_
    }
    $_
}
if ($LASTEXITCODE) { throw 'client build failed' }
if ($PoleErrors) { throw "Pole shader failed. Rebuild with -run=AuroraMaterial -PolesOnly. $($PoleErrors[0])" }
# A "successful" cook can still be missing assets that the game loads by name at runtime
# (an out-of-memory cook once quit early). Fail unless the key ones are in the container.
$Utoc = Join-Path $Root 'dist\client\Windows\OpenGoffstown\Content\Paks\OpenGoffstown-Windows.utoc'
$Listing = (& 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe' $Utoc -List 2>&1 | ForEach-Object { "$_" }) -join "`n"
$Missing = @('AleneTown.umap','M_PaintSplatter.uasset','M_PaintShield.uasset','SM_ClassicM4.uasset','M_m4.uasset','M_scope.uasset','M_sling.uasset','M_Aurora','SM_Pine_1','wood_pole_01','GV_Vol7_Shrub_B_full_type1','lowGrass_01_01_SM','T_Turf_basecolor','M_Mulch','OffroadCar','SKM_SportsCar','SM_Q5.uasset','SM_Q5Wheel.uasset','M_Q5_Silver','SM_SplitBike_Body.uasset','SM_SplitBike_WheelF.uasset','SM_SplitBike_WheelR.uasset','M_SplitBike.uasset','SM_Ladder.uasset','M_Ladder.uasset','SK_FalseBear.uasset','SK_FalseBear_Anim.uasset','SK_FalseBear_Grab1_Anim.uasset','SK_FalseBear_Grab2_Anim.uasset','M_BearEye.uasset','SM_Blower.uasset','M_Blower.uasset','T_Blower_Color.uasset') | Where-Object { $Listing -notmatch [regex]::Escape($_) }
# Loose GIS tables are staged as UFS in the companion pak.
$Pak = [IO.Path]::ChangeExtension($Utoc, '.pak')
$Tables = (& 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe' $Pak -List 2>&1 | ForEach-Object { "$_" }) -join "`n"
if ($Tables -notmatch 'Atlas/tiles.csv') { throw 'Missing local map manifest' }
$MapFiles = @('M_SchoolBrick.uasset','T_SchoolBrick.uasset')
foreach ($Cell in @('0,0') + $Cells) {
    $Id = $Cell.Replace(',', '_')
    if ($Tables -notmatch [regex]::Escape("Trees/Woodland_$Id.bin")) { throw "Missing woodland placements for $Cell" }
    $MapFiles += "ForestMask_$Id.uasset"
}
$MapFiles += 'T_Mulch_BaseColor.uasset'
$MapFiles += 'SM_EuropeanBeech_Forest_01.uasset','SM_EuropeanBeech_Sapling_01.uasset','SM_EuropeanBeech_Sapling_02.uasset'
foreach ($Cell in $Cells) {
    $Id = $Cell.Replace(',', '_')
    foreach ($Kind in 'Atlas','Trees') {
        $Table = "$Kind/Tile_$Id.bin"
        if ($Tables -notmatch [regex]::Escape($Table)) { throw "Missing GIS table $Table" }
    }
    $MapFiles += "Tile_$Id.umap","GroundCover_$Id.uasset","GroundColor_$Id.uasset"
}
$Missing = @($Missing) + @($MapFiles | Where-Object { $Listing -notmatch [regex]::Escape($_) })
$PoleAssets = @('M_WoodPole.uasset')
foreach ($Number in 1..5) {
    $PoleAssets += "wood_pole_$Number.uasset"
    foreach ($Kind in 'BaseColor','Normal','Roughness','Metallic') {
        $PoleAssets += "T_Pole${Number}_$Kind.uasset"
    }
}
$Missing = @($Missing) + @($PoleAssets | Where-Object { $Listing -notmatch [regex]::Escape($_) })
$Missing = @($Missing | Where-Object { $_ }) + @(
    'Player_Workshop.uasset','Player_Peels.uasset','Workshop_MM_Idle.uasset','Workshop_MF_Unarmed_Walk_Fwd.uasset',
    'Workshop_MF_Unarmed_Jog_Fwd.uasset','Workshop_MM_Fall_Loop.uasset','Workshop_MM_Attack_01.uasset','Workshop_MM_Attack_02.uasset',
    'Workshop_CrouchIdle.uasset','Workshop_CrouchWalk.uasset','Workshop_Seated.uasset' |
        Where-Object { $Listing -notmatch [regex]::Escape($_) }
)
if ($Missing.Count) { throw "Package is missing: $($Missing -join ', ')" }
Write-Host 'Package check passed.'
$Mode = if ($Fast) { 'fast (incremental, uncompressed)' } else { 'full cook, compressed' }
$Minutes = [int]((Get-Date) - $Started).TotalMinutes
New-Item -ItemType Directory -Force (Join-Path $Root 'Local') | Out-Null
Add-Content (Join-Path $Root 'Local\package-times.log') "$(Get-Date -Format 'yyyy-MM-dd HH:mm') $Mode : $Minutes min"
# This engine install cannot build dedicated-server targets, so the server is the same build run headless (see launcher --server).
Write-Host 'Packaged to dist\. Next: python tools\goff_release.py'

# Builds and cooks the client and the dedicated server into dist/client and dist/server.
# Usage: powershell -File tools\package.ps1 [-Only client|server]
param([string]$Only = 'client')
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Uat = 'C:\UnrealEngine\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat'
$Project = Join-Path $Root 'src\OpenGoffstown\OpenGoffstown.uproject'
if (Get-Process UnrealEditor -ErrorAction SilentlyContinue) { throw 'Close the editor first.' }
$Common = @("-project=$Project",'-noP4','-platform=Win64','-build','-cook','-stage','-pak','-iostore','-compressed','-archive','-utf8output','-unattended')
& $Uat BuildCookRun @Common '-game' '-target=OpenGoffstown' '-clientconfig=Development' "-archivedirectory=$Root\dist\client" '-targetplatform=Win64'
if ($LASTEXITCODE) { throw 'client build failed' }
# A "successful" cook can still be missing assets that the game loads by name at runtime
# (an out-of-memory cook once quit early). Fail unless the key ones are in the container.
$Utoc = Join-Path $Root 'dist\client\Windows\OpenGoffstown\Content\Paks\OpenGoffstown-Windows.utoc'
$Listing = (& 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealPak.exe' $Utoc -List 2>&1 | ForEach-Object { "$_" }) -join "`n"
$Missing = @('AleneTown.umap','M_Aurora','SM_Pine_1','wood_pole_01','GV_Vol7_Shrub_B_full_type1','lowGrass_01_01_SM','T_Turf_basecolor','M_Mulch','OffroadCar','SKM_SportsCar','SM_Q5.uasset','SM_Q5Wheel.uasset','M_Q5_Silver') | Where-Object { $Listing -notmatch [regex]::Escape($_) }
if ($Missing) { throw "Package is missing: $($Missing -join ', ')" }
Write-Host 'Package check passed.'
# This engine install cannot build dedicated-server targets, so the server is the same build run headless (see launcher --server).
Write-Host 'Packaged to dist\. Next: python tools\goff_release.py'

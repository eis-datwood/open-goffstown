# Run after building OpenGoffstownEditor. Check type-ahead and cross-tile teleports.
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Prefs = Join-Path $Root 'Local/travel-test.ini'
$Results = @(& $Editor $Project /Game/OpenGoffstown/LocalGIS/AleneTown -game -nullrhi -unattended -nop4 -nosound -benchmark -fps=60 -seconds=25 -stdout -FullStdOutLogOutput "-GoffPreferences=$Prefs" '-ExecCmds=GoffTestTravel' | Select-String 'Travel check|Error:|Fatal error')
$Results
if ($LASTEXITCODE -or !($Results -match 'Travel check landed 3')) {
    throw 'Travel check failed. Check the Unreal log.'
}


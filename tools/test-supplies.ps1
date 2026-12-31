# Run after building OpenGoffstownEditor. Check type-ahead and supply commands.
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Prefs = Join-Path $Root 'Local/supply-test.ini'
$Results = @(& $Editor $Project /Game/OpenGoffstown/LocalGIS/AleneTown -game -nullrhi -unattended -nop4 -nosound -benchmark -fps=60 -seconds=5 -stdout -FullStdOutLogOutput "-GoffPreferences=$Prefs" '-ExecCmds=GoffTestSupplies' | Select-String 'Supply check|Error:|Fatal error')
$Results
if ($LASTEXITCODE -or !($Results -match 'Supply check items=5 pickups=1 failures=0')) {
    throw 'Supply check failed. Check the Unreal log.'
}


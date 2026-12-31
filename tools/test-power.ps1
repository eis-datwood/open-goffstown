# Run after building OpenGoffstownEditor. Stream each level and verify poles and seam spans.
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Prefs = Join-Path $Root 'Local/power-test.ini'
$Results = @(& $Editor $Project /Game/OpenGoffstown/LocalGIS/AleneTown -game -nullrhi -unattended -nop4 -nosound -benchmark -fps=60 -seconds=5 -stdout -FullStdOutLogOutput "-GoffPreferences=$Prefs" '-ExecCmds=GoffTestPower' | Select-String 'Power check|No terrain for power|Error:|Fatal error')
$Results
if ($LASTEXITCODE -or !($Results -match 'Power check supports=[1-9][0-9]* spans=[1-9][0-9]* failures=0')) {
    throw 'Power check failed. Check the Unreal log.'
}

# Run in a disposable standalone editor game after gis/check_school.py.
$ErrorActionPreference = 'Stop'
$Project = Join-Path (Split-Path $PSScriptRoot -Parent) 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Results = @(& $Editor $Project /Game/OpenGoffstown/LocalGIS/AleneTown -game -nullrhi -unattended -nop4 -nosound -benchmark -fps=60 -seconds=5 -stdout -FullStdOutLogOutput '-ExecCmds=GoffTestSchool' | Select-String 'School route|School missing|Error:|Fatal error')
$Results
if ($LASTEXITCODE -or !($Results -match 'School route samples=[1-9][0-9]* missing=0 blocked=0')) {
    throw 'School collision check failed. Check the Unreal log.'
}

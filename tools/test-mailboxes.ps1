# Run after building OpenGoffstownEditor. Stream each level and probe the new posts.
$ErrorActionPreference = 'Stop'
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'src/OpenGoffstown/OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Prefs = Join-Path $Root 'Local/mailbox-test.ini'
$Results = @(& $Editor $Project /Game/OpenGoffstown/LocalGIS/AleneTown -game -nullrhi -unattended -nop4 -nosound -benchmark -fps=60 -seconds=5 -stdout -FullStdOutLogOutput "-GoffPreferences=$Prefs" '-ExecCmds=GoffTestMailboxes' | Select-String 'Mailbox check|Mailbox off ground|Error:|Fatal error')
$Results
if ($LASTEXITCODE -or !($Results -match 'Mailbox check grounded=([1-9][0-9]*) expected=\1 failures=0')) {
    throw 'Mailbox check failed. Check the Unreal log.'
}

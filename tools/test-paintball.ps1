# Run from the repository root with a built editor and AleneTown.
$ErrorActionPreference='Stop'
$logs=Join-Path $env:TEMP ("GoffPaint-"+[guid]::NewGuid())
New-Item -ItemType Directory -Path $logs | Out-Null
$project=(Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
$editor='C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$options='-game -unattended -nop4 -nullrhi -nosound -CheckPaintball -PktLag=60 -PktLoss=2 -ExecCmds="t.MaxFPS 60"'
$server=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project /Game/OpenGoffstown/LocalGIS/AleneTown?listen -port=17952 -MULTIHOME=127.0.0.1 -seconds=40 -PlayerName=Player1001 -abslog=$logs/PaintHost.log $options"
Start-Sleep 12
$guest=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project 127.0.0.1:17952 -seconds=24 -PlayerName=Player1002 -abslog=$logs/PaintGuest.log $options"
if (!$guest.WaitForExit(110000)) { throw "Guest timeout. See $logs" }
if (!$server.WaitForExit(85000)) { throw "Host timeout. See $logs" }

foreach ($role in 'Host','Guest') {
    $log=Get-Content "$logs/Paint$role.log" -Raw
    if ($log -notmatch 'PaintCheck team=[12] live=1 score=[1-4]' -or
        $log -notmatch 'PaintCheck team=0 live=0 score=5 result=(Red|Blue) wins!' -or
        $log -match 'Fatal error|Assertion failed|Ensure condition failed') {
        throw "Paintball regression on $role. See $logs"
    }
    Write-Host "$role saw scoring, victory and cleanup"
}

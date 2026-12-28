# Run from the repository root with a built editor and AleneTown.
param([switch]$Rendered)
$ErrorActionPreference='Stop'
$logs=Join-Path $env:TEMP ("GoffPaint-"+[guid]::NewGuid())
New-Item -ItemType Directory -Path $logs | Out-Null
$project=(Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
$editor='C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$options='-game -unattended -nop4 -nullrhi -nosound -CheckPaintball -PktLag=60 -PktLoss=0 -ExecCmds="t.MaxFPS 60"'
if ($Rendered) { $options=$options.Replace('-nullrhi','-RenderOffscreen -ResX=1280 -ResY=720 -windowed') }
foreach ($role in 'Host','Guest') {
    Set-Content "$logs/$role.ini" "[Character]`nOutfit=peels" -Encoding ascii
}
Write-Host $logs
$server=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project /Game/OpenGoffstown/LocalGIS/AleneTown?listen -port=17952 -MULTIHOME=127.0.0.1 -seconds=66 -PlayerName=Player1001 -GoffPreferences=$logs/Host.ini -PaintCapture=$logs/Host.png -abslog=$logs/PaintHost.log $options"
Start-Sleep 12
$guest=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project 127.0.0.1:17952 -seconds=48 -PlayerName=Player1002 -GoffPreferences=$logs/Guest.ini -PaintCapture=$logs/Guest.png -abslog=$logs/PaintGuest.log $options"
if (!$guest.WaitForExit(110000)) { throw "Guest timeout. See $logs" }
if (!$server.WaitForExit(85000)) { throw "Host timeout. See $logs" }

foreach ($role in 'Host','Guest') {
    $log=Get-Content "$logs/Paint$role.log" -Raw
    if ($log -notmatch 'PaintScope zoom=1' -or
        $log -notmatch 'PaintScope restore=1' -or
        $log -notmatch 'PaintProtection step=4 active=1 base=1' -or
        $log -notmatch 'PaintProtection step=10 active=0 base=1' -or
        $log -notmatch 'PaintWear step=1 marks=[1-9]' -or
        $log -notmatch 'PaintWear step=11 marks=0' -or
        $log -match 'Incorrect team base|Could not leave base|Instant paintball hit|Paint cleanup failed|Failed to compile Material.*M_PaintSplatter' -or
        $log -notmatch 'PaintCheck team=[12] live=1 score=[1-4]' -or
        $log -notmatch 'PaintCheck team=0 live=0 score=5 result=(Red|Blue) wins!' -or
        $log -match 'Fatal error|Assertion failed|Ensure condition failed') {
        throw "Paintball regression on $role. See $logs"
    }
    Write-Host "$role saw temporary paint, scoring, victory and cleanup"
}

# Run from the repository root with a built editor and AleneTown.
$ErrorActionPreference='Stop'
$logs=Join-Path $env:TEMP ("GoffRide-"+[guid]::NewGuid())
New-Item -ItemType Directory -Path $logs | Out-Null
$project=(Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
$editor='C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$options='-game -unattended -nop4 -nullrhi -nosound -CheckRideNet -PktLag=60 -PktLoss=2 -ExecCmds="t.MaxFPS 60"'
$server=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project /Game/OpenGoffstown/LocalGIS/AleneTown?listen -port=17949 -MULTIHOME=127.0.0.1 -seconds=65 -PlayerName=Player1001 -abslog=$logs/RideHost.log $options"
Start-Sleep 12
$guest=Start-Process $editor -WindowStyle Hidden -PassThru -ArgumentList "$project 127.0.0.1:17949 -seconds=44 -PlayerName=Player1002 -abslog=$logs/RideGuest.log $options"
if (!$guest.WaitForExit(110000)) { throw "Guest timeout. See $logs" }
if (!$server.WaitForExit(85000)) { throw "Host timeout. See $logs" }

function Get-RidePosition($Role) {
    $log=Get-Content "$logs/Ride$Role.log" -Raw
    if ($log -match 'No owning connection|CreateSavedMove: Hit limit|Fatal error') { throw "Network regression. See $logs" }
    if ($log -notmatch "RideNet $Role X=([-0-9.]+) Y=([-0-9.]+) Z=([-0-9.]+) chat=1") { throw "Missing exit or chat. See $logs" }
    Write-Host $Matches[0]
    return @([double]$Matches[1],[double]$Matches[2],[double]$Matches[3])
}
$hostPosition=Get-RidePosition Host
$guestPosition=Get-RidePosition Guest
if ((Get-Content "$logs/RideHost.log" -Raw) -notmatch 'RideNet distance ([0-9.]+)' -or [double]$Matches[1] -lt 500) { throw "Ride too short. See $logs" }
foreach ($axis in 0..2) {
    if ([Math]::Abs($hostPosition[$axis]-$guestPosition[$axis]) -gt 5) { throw "Exit positions disagree. See $logs" }
}
foreach ($role in 'Host','Guest') {
    $log=Get-Content "$logs/Ride$role.log" -Raw
    if ($log -notmatch 'RideNet trees 0' -or $log -notmatch 'RideNet trees 1') { throw "Tree command failed on $role. See $logs" }
    $samples=[regex]::Matches($log,"RideNet interior $($role.ToLower()) BlenderShell ([^\r\n]+)")
    if ($samples.Count -ne 2 -or $samples[0].Groups[1].Value -ne $samples[1].Groups[1].Value -or $log -match 'BlenderShell NOT Supported') { throw "House base regression on $role. See $logs" }
    if ($role -eq 'Host' -and $log -notmatch 'RideNet completion /treecollision') { throw "Missing slash suggestion" }
}
if ($log -notmatch 'RideNet reboard 1') { throw "Passenger could not reboard. See $logs" }
$frames=[regex]::Matches($log,'RideFrame ([\d.]+) ([-\d.]+) ([-\d.]+) ([\d.]+)')
$fast=0
foreach ($frame in $frames) {
    if ([double]$frame.Groups[3].Value -gt 2800) {
        if ([double]$frame.Groups[4].Value -gt 0.1) { throw "Parking damping at speed" }
        $fast++
    }
}
if ($fast -lt 30) { throw "Insufficient high-speed passenger frames. See $logs" }
Write-Host "Passenger exit, re-entry, house, chat and $fast high-speed frames passed. See $logs"

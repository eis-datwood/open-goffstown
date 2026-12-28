$ErrorActionPreference = 'Stop'
$folder = Join-Path $env:TEMP ("GoffName-"+[guid]::NewGuid())
New-Item -ItemType Directory -Path $folder | Out-Null
$project = (Resolve-Path src/OpenGoffstown/OpenGoffstown.uproject).Path
$editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
foreach ($step in 'Save','Restart') {
    $command = 'GoffCheckPreferredName'
    if ($step -eq 'Save') { $command += ' Player4312' }
    $log = Join-Path $folder "$step.log"
    & $editor $project /Game/OpenGoffstown/LocalGIS/AleneTown -game -unattended -nullrhi -nosound -nop4 -PlayerName=Player1001 "-GoffPreferences=$folder/settings.ini" "-abslog=$log" "-ExecCmds=$command,QUIT" -seconds=12
    if ($LASTEXITCODE -ne 0 -or !(Select-String -Path $log -Pattern 'PreferredNameCheck passed Player4312' -Quiet)) {
        throw "Name check failed on $step. See $log"
    }
    Write-Host "$step passed"
}

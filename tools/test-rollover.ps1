# Run after building OpenGoffstownEditor. Each case starts a fresh local game.
$ErrorActionPreference = 'Stop'
$Project = Join-Path (Split-Path $PSScriptRoot -Parent) 'src\OpenGoffstown\OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
foreach ($Role in 'Solo','Host','Passenger') {
    $Map = '/Game/OpenGoffstown/LocalGIS/AleneTown'
    $Options = @('-game','-nullrhi','-unattended','-nop4','-nosound','-benchmark','-fps=60',
        '-seconds=18','-stdout','-FullStdOutLogOutput','-ExecCmds=GoffTestRollover')
    if ($Role -eq 'Host') { $Map += '?listen' }
    if ($Role -eq 'Passenger') { $Options += '-TestPassenger' }
    $Checks = @(& $Editor $Project $Map @Options | Select-String 'Q5Roll ')
    $Checks | ForEach-Object { Write-Host "$Role $_" }
    if ($LASTEXITCODE -ne 0 -or $Checks.Count -ne 10 -or @($Checks -notmatch 'PASS').Count) {
        throw "$Role rollover camera regression. Check the Unreal log."
    }
}

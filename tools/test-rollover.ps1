# Run after building OpenGoffstownEditor. Each case starts a fresh local game.
param([switch]$Workshop)
$ErrorActionPreference = 'Stop'
$Project = Join-Path (Split-Path $PSScriptRoot -Parent) 'src\OpenGoffstown\OpenGoffstown.uproject'
$Editor = 'C:\UnrealEngine\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
foreach ($Role in 'Solo','Host','Passenger') {
    $Map = '/Game/OpenGoffstown/LocalGIS/AleneTown'
    $Options = @('-game','-nullrhi','-unattended','-nop4','-nosound','-benchmark','-fps=60',
        '-seconds=18','-stdout','-FullStdOutLogOutput','-ExecCmds=GoffTestRollover')
    if ($Role -eq 'Host') { $Map += '?listen' }
    if ($Role -eq 'Passenger') { $Options += '-TestPassenger' }
    if ($Workshop) { $Options += '-WorkshopSeatCheck' }
    $Results = @(& $Editor $Project $Map @Options | Select-String 'Q5Roll |WorkshopPose ')
    $Checks = @($Results | Where-Object { $_ -match 'Q5Roll ' })
    $PoseChecks = @($Results | Where-Object { $_ -match 'WorkshopPose ' })
    $Checks | ForEach-Object { Write-Host "$Role $_" }
    if ($LASTEXITCODE -ne 0 -or $Checks.Count -ne 11 -or @($Checks -notmatch 'PASS').Count) {
        throw "$Role rollover camera regression. Check the Unreal log."
    }
    if ($Workshop) {
        $PoseChecks | ForEach-Object { Write-Host "$Role $_" }
        if ($PoseChecks.Count -ne 3 -or @($PoseChecks -notmatch 'PASS').Count) {
            throw "$Role Workshop pose regression. Check the Unreal log."
        }
    }
}

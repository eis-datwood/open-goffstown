# Builds the Open Goffstown launcher and its installer (Velopack).
#   tools\package-launcher.ps1                 # builds dist\launcher\OpenGoffstown-win-Setup.exe and update packages
#   tools\package-launcher.ps1 -Publish -Pre   # also uploads them to a GitHub release (needs a GitHub token in GH_TOKEN)
# Needs the .NET 8 SDK and the Velopack tool:  dotnet tool install -g vpk
param([switch]$Publish, [switch]$Pre)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$project = Join-Path $root 'launcher\GoffLauncher\GoffLauncher.csproj'
$version = (Select-String -Path $project -Pattern '<Version>([^<]+)</Version>').Matches[0].Groups[1].Value
$stage = Join-Path $root 'dist\launcher-publish'
$out = Join-Path $root 'dist\launcher'
Remove-Item $stage,$out -Recurse -Force -ErrorAction SilentlyContinue
dotnet publish $project -c Release -r win-x64 --self-contained true -p:PublishSingleFile=false -o $stage
if ($LASTEXITCODE) { throw 'publish failed' }
$icon = Join-Path $root 'src\OpenGoffstown\Build\Windows\Application.ico'
vpk pack --packId OpenGoffstownLauncher --packVersion $version --packDir $stage --mainExe GoffLauncher.exe --packTitle 'Open Goffstown' --icon $icon --outputDir $out
if ($LASTEXITCODE) { throw 'vpk pack failed' }
if ($Publish) {
    $args = @('upload','github','--repoUrl','https://github.com/eis-datwood/open-goffstown','--outputDir',$out,'--token',$env:GH_TOKEN,'--publish','--releaseName',"Open Goffstown launcher $version",'--tag',"launcher-v$version")
    if ($Pre) { $args += '--pre' }
    vpk @args
}
Write-Host "Launcher $version built in $out"

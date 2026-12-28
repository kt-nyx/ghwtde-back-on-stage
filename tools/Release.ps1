# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
 [string]$OutputDirectory=(Join-Path $env:LOCALAPPDATA 'GHWTDEControllerRecovery/releases'),
 [string]$BuildDirectory=(Join-Path $env:LOCALAPPDATA 'GHWTDEControllerRecovery/build-release'),
 [string]$QbcPath,
 [string]$GameDirectory,
 [string]$Tag
)
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$version=[regex]::Match((Get-Content -LiteralPath "$repo/CMakeLists.txt" -Raw),'VERSION\s+(\d+\.\d+\.\d+)').Groups[1].Value
if(!$version -or ($Tag -and $Tag -cne "v$version")){throw 'Release tag must match the version in CMakeLists.txt.'}
$dirty=@(& git -C $repo status --porcelain --untracked-files=normal)
if($LASTEXITCODE -ne 0 -or $dirty.Count){throw 'Commit source changes before making a release.'}
& "$PSScriptRoot/Build-Recovery.ps1" -BuildDirectory $BuildDirectory -QbcPath $QbcPath -GameDirectory $GameDirectory -Configuration Release
New-Item -ItemType Directory -Force -Path $OutputDirectory|Out-Null
$stage=Join-Path $OutputDirectory ('package-'+[guid]::NewGuid().ToString('N'))
& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $BuildDirectory -ScriptDirectory "$BuildDirectory/scripts" -OutputDirectory $stage
$name="Back-on-Stage-GHWTDE-$version"
$binary=Join-Path $OutputDirectory "$name.zip"
$source=Join-Path $OutputDirectory "$name-source.zip"
if((Test-Path -LiteralPath $binary) -or (Test-Path -LiteralPath $source)){throw 'Release assets already exist; choose a fresh output directory.'}
Compress-Archive -Path "$stage/*" -DestinationPath $binary
& git -C $repo archive --format=zip "--prefix=$name-source/" "--output=$source" HEAD
if($LASTEXITCODE -ne 0){throw 'Source archive failed.'}
@($binary,$source)|ForEach-Object { $h=Get-FileHash -LiteralPath $_ -Algorithm SHA256; "$($h.Hash.ToLowerInvariant())  $([IO.Path]::GetFileName($_))" }|Set-Content -LiteralPath (Join-Path $OutputDirectory 'SHA256SUMS.txt') -Encoding ascii
Copy-Item -LiteralPath "$BuildDirectory/scripts/script-build-report.json" -Destination (Join-Path $OutputDirectory 'script-build-report.json')
Write-Output "Release assets ready in $OutputDirectory. Nothing was installed or published."

# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory,[Parameter(Mandatory)][string]$ScriptDirectory,[Parameter(Mandatory)][string]$OutputDirectory)
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$version=[regex]::Match((Get-Content -LiteralPath "$repo/CMakeLists.txt" -Raw),'VERSION\s+(\d+\.\d+\.\d+)').Groups[1].Value
if(-not $version) {throw 'Missing package version in CMakeLists.txt.'}
$dependencyPath=Join-Path $ScriptDirectory 'script-dependencies.json'
$dependencies=Get-Content -LiteralPath $dependencyPath -Raw|ConvertFrom-Json
$golden=Get-Content -LiteralPath (Join-Path $repo 'config/script-dependencies.json') -Raw|ConvertFrom-Json
if($dependencies.schema -ne 1 -or -not @($dependencies.functions).Count -or
   ($dependencies|ConvertTo-Json -Depth 8 -Compress) -cne ($golden|ConvertTo-Json -Depth 8 -Compress)) {throw 'Staged script dependencies differ from the source compatibility contract. Rebuild scripts.'}
$scriptReport=Get-Content -LiteralPath (Join-Path $ScriptDirectory 'script-build-report.json') -Raw|ConvertFrom-Json
$scriptBinary=Join-Path $ScriptDirectory 'DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen'
if($scriptReport.sourceKind -ne 'own-code-only' -or $scriptReport.gameFilesRead -ne $false -or
   $scriptReport.factoryDefinitions -ne 0 -or
   $scriptReport.scriptSHA256 -cne (Get-FileHash -LiteralPath $scriptBinary -Algorithm SHA256).Hash.ToLowerInvariant() -or
   $scriptReport.bytes -ne (Get-Item -LiteralPath $scriptBinary).Length) {throw 'Staged scripts are not a verified own-code-only build. Rebuild scripts.'}
$OutputDirectory=[IO.Path]::GetFullPath($OutputDirectory)
if(Test-Path -LiteralPath $OutputDirectory){
 if(!(Test-Path -LiteralPath $OutputDirectory -PathType Container) -or
    ((Get-Item -LiteralPath $OutputDirectory -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
    @(Get-ChildItem -LiteralPath $OutputDirectory -Force).Count){throw 'Use a nonexistent or empty ordinary package directory.'}
}
function CopyAsset([string]$Source,[string]$Relative){$dest=Join-Path $OutputDirectory $Relative;New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent)|Out-Null;Copy-Item -LiteralPath $Source -Destination $dest}
$files=@('dinput8.dll','GHWTDEControllerRecovery.ini','DATA/MODS/GHWTDEControllerRecovery/Mod.ini','DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')
CopyAsset "$BuildDirectory/Release/dinput8.dll" $files[0]
CopyAsset "$repo/config/GHWTDEControllerRecovery.ini" 'GHWTDEControllerRecovery.ini.example'
CopyAsset "$ScriptDirectory/$($files[2])" $files[2]
CopyAsset "$ScriptDirectory/$($files[3])" $files[3]
foreach($name in @('Install-Recovery.ps1','Remove-Recovery.ps1')){CopyAsset "$repo/tools/$name" "tools/$name"}
CopyAsset "$repo/tools/Install.cmd" 'Install.cmd'
CopyAsset "$repo/README.md" 'README.md'
CopyAsset "$repo/LICENSE" 'LICENSE'
CopyAsset "$repo/NOTICE.md" 'NOTICE.md'
CopyAsset "$repo/docs/compatibility.txt" 'docs/compatibility.txt'
CopyAsset "$repo/vendor/minhook/LICENSE.txt" 'THIRD-PARTY-NOTICES.txt'
$baseline=[ordered]@{
 'GHWT_Definitive.exe'='ddb3cceafeeaae4084dad39894731829e451b7d0d5c1ec3b6594c9844d97a79a'
 'GHWTDE.dll'='bbe9b29940fce311e3164d6ed4cc20eb28c11ff22b555f549448c4a6a5a82b84'
 'SDL2.dll'='25003b5bb2bda0d5b558d357cd8eb6c96fa20d776b815950b46ff3444791d1cf'
}
$manifest=[ordered]@{schema=1;product='GHWTDEControllerRecovery';version=$version;files=@($files|ForEach-Object{$source=$_;if($_ -eq 'GHWTDEControllerRecovery.ini'){$source+='.example'};@{relative_path=$_;sha256=(Get-FileHash -LiteralPath (Join-Path $OutputDirectory $source) -Algorithm SHA256).Hash.ToLowerInvariant()}});supported_baseline=@($baseline.Keys|ForEach-Object{@{relative_path=$_;sha256=$baseline[$_]}});script_dependencies=$dependencies}
$manifest|ConvertTo-Json -Depth 6|Set-Content -LiteralPath "$OutputDirectory/manifest.json" -Encoding UTF8
Write-Output "Packaged drop-in assets and an example configuration in $OutputDirectory. No installation occurred."

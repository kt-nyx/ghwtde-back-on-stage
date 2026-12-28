# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param([Parameter(Mandatory)][string]$BuildDirectory,[Parameter(Mandatory)][string]$ScriptDirectory,[Parameter(Mandatory)][string]$OutputDirectory,[string]$MetadataDirectory)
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
if(-not $MetadataDirectory){$MetadataDirectory=$OutputDirectory+'-metadata'}
$MetadataDirectory=[IO.Path]::GetFullPath($MetadataDirectory)
if($MetadataDirectory.Equals($OutputDirectory,[StringComparison]::OrdinalIgnoreCase) -or
   $MetadataDirectory.StartsWith($OutputDirectory.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase) -or
   $OutputDirectory.StartsWith($MetadataDirectory.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Player and developer metadata directories must be separate.'}
foreach($folder in @($OutputDirectory,$MetadataDirectory)){
 if(Test-Path -LiteralPath $folder){
  if(!(Test-Path -LiteralPath $folder -PathType Container) -or
     ((Get-Item -LiteralPath $folder -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) -or
     @(Get-ChildItem -LiteralPath $folder -Force).Count){throw 'Use nonexistent or empty ordinary package and metadata directories.'}
 }
}
function CopyAsset([string]$Source,[string]$Relative){$dest=Join-Path $OutputDirectory $Relative;New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent)|Out-Null;Copy-Item -LiteralPath $Source -Destination $dest}
$mod='DATA/MODS/GHWTDEControllerRecovery'
$files=@('plugins/BackOnStage.asi',"$mod/Mod.ini","$mod/Scripts/GHWTDEControllerRecovery.qb.xen","$mod/GHWTDEControllerRecovery.ini.example","$mod/LICENSE","$mod/NOTICE.md","$mod/THIRD-PARTY-NOTICES.txt",'README.md')
CopyAsset "$BuildDirectory/Release/BackOnStage.asi" $files[0]
CopyAsset "$ScriptDirectory/$($files[1])" $files[1]
CopyAsset "$ScriptDirectory/$($files[2])" $files[2]
CopyAsset "$repo/config/GHWTDEControllerRecovery.ini" $files[3]
CopyAsset "$repo/LICENSE" $files[4]
CopyAsset "$repo/NOTICE.md" $files[5]
CopyAsset "$repo/vendor/minhook/LICENSE.txt" $files[6]
CopyAsset "$repo/README.md" 'README.md'
$baseline=[ordered]@{
 'GHWT_Definitive.exe'='ddb3cceafeeaae4084dad39894731829e451b7d0d5c1ec3b6594c9844d97a79a'
 'GHWTDE.dll'='bbe9b29940fce311e3164d6ed4cc20eb28c11ff22b555f549448c4a6a5a82b84'
 'SDL2.dll'='25003b5bb2bda0d5b558d357cd8eb6c96fa20d776b815950b46ff3444791d1cf'
}
$manifest=[ordered]@{schema=1;product='GHWTDEControllerRecovery';version=$version;files=@($files|ForEach-Object{@{relative_path=$_;sha256=(Get-FileHash -LiteralPath (Join-Path $OutputDirectory $_) -Algorithm SHA256).Hash.ToLowerInvariant()}});supported_baseline=@($baseline.Keys|ForEach-Object{@{relative_path=$_;sha256=$baseline[$_]}});script_dependencies=$dependencies}
New-Item -ItemType Directory -Force -Path $MetadataDirectory|Out-Null
$manifest|ConvertTo-Json -Depth 6|Set-Content -LiteralPath "$MetadataDirectory/manifest.json" -Encoding UTF8
Copy-Item -LiteralPath (Join-Path $ScriptDirectory 'script-build-report.json') -Destination (Join-Path $MetadataDirectory 'script-build-report.json')
Write-Output "Player files ready in $OutputDirectory; developer verification metadata is separate in $MetadataDirectory. No installation occurred."

# SPDX-License-Identifier: GPL-3.0-or-later
# Synthetic staging files only. This never installs or executes the add-on.
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
$root=Join-Path $env:TEMP ('back-on-stage-package-fixtures-'+[guid]::NewGuid().ToString('N'))
$build=Join-Path $root 'build';$scripts=Join-Path $root 'scripts';$stage=Join-Path $root 'player';$meta=Join-Path $root 'developer'
$mod='DATA/MODS/GHWTDEControllerRecovery'
$checks=0
function Check($value,[string]$message){if(-not $value){throw "FAILED: $message"};$script:checks++}
function WriteFile([string]$path,[string]$text){New-Item -ItemType Directory -Force -Path (Split-Path -Parent $path)|Out-Null;[IO.File]::WriteAllText($path,$text)}
function Digest([string]$path){(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()}
function Refuses($work,[string]$pattern){try{& $work|Out-Null}catch{Check ($_.Exception.Message -match $pattern) "Refusal $pattern / $($_.Exception.Message)";return};throw "Expected refusal: $pattern"}
WriteFile "$build/Release/BackOnStage.asi" 'SYNTHETIC PACKAGE TEST; NOT A LIBRARY'
WriteFile "$scripts/$mod/Mod.ini" '[ModInfo]'
$qb="$scripts/$mod/Scripts/GHWTDEControllerRecovery.qb.xen"
WriteFile $qb 'SYNTHETIC OWN SCRIPT PACKAGE FIXTURE'
Copy-Item -LiteralPath "$repo/config/script-dependencies.json" -Destination "$scripts/script-dependencies.json"
$report=@{sourceKind='own-code-only';gameFilesRead=$false;factoryDefinitions=0;scriptSHA256=Digest $qb;bytes=(Get-Item -LiteralPath $qb).Length}
WriteFile "$scripts/script-build-report.json" ($report|ConvertTo-Json)
& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $build -ScriptDirectory $scripts -OutputDirectory $stage -MetadataDirectory $meta|Out-Null
$expected=@('plugins/BackOnStage.asi',"$mod/Mod.ini","$mod/Scripts/GHWTDEControllerRecovery.qb.xen","$mod/GHWTDEControllerRecovery.ini.example","$mod/LICENSE","$mod/NOTICE.md","$mod/THIRD-PARTY-NOTICES.txt",'README.md')
# Windows runners may expand an 8.3 TEMP alias in FullName. Build relative
# names from directory entries instead of slicing a possibly different prefix.
function PlayerFiles([string]$folder,[string]$prefix='') {
 foreach($item in Get-ChildItem -LiteralPath $folder) {
  if($item.PSIsContainer){PlayerFiles $item.FullName ($prefix+$item.Name+'/')}
  else {$prefix+$item.Name}
 }
}
$actual=@(PlayerFiles $stage)
Check (@(Compare-Object $expected $actual).Count -eq 0) 'Player stage contains only the eight intended files'
Check (-not(Test-Path -LiteralPath "$stage/dinput8.dll") -and -not(Test-Path -LiteralPath "$stage/Install.cmd") -and -not(Test-Path -LiteralPath "$stage/manifest.json")) 'No standard DLL, installer or manifest is shipped to players'
$manifest=Get-Content -LiteralPath "$meta/manifest.json" -Raw|ConvertFrom-Json
Check ($manifest.files.Count -eq 8 -and $manifest.supported_baseline.Count -eq 3 -and $manifest.script_dependencies.functions.Count -gt 0) 'External manifest retains file hashes and scoped compatibility proof'
foreach($file in $manifest.files){Check ((Digest (Join-Path $stage $file.relative_path)) -eq $file.sha256) "Actual player asset hash: $($file.relative_path)"}
Check ((Get-Content -LiteralPath "$meta/script-build-report.json" -Raw|ConvertFrom-Json).gameFilesRead -eq $false) 'Own-code script report stays outside player files'
Refuses {& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $build -ScriptDirectory $scripts -OutputDirectory $stage} 'empty ordinary'
Refuses {& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $build -ScriptDirectory $scripts -OutputDirectory "$root/overlap" -MetadataDirectory "$root/overlap/developer"} 'must be separate'
$report.sourceKind='adapted-native-code';WriteFile "$scripts/script-build-report.json" ($report|ConvertTo-Json)
Refuses {& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $build -ScriptDirectory $scripts -OutputDirectory "$root/rejected"} 'own-code-only'
Check (-not(Test-Path -LiteralPath "$root/rejected")) 'Rejected script provenance writes no player directory'
$report.sourceKind='own-code-only';WriteFile "$scripts/script-build-report.json" ($report|ConvertTo-Json);WriteFile $qb 'CHANGED AFTER COMPILATION'
Refuses {& "$PSScriptRoot/Package-Recovery.ps1" -BuildDirectory $build -ScriptDirectory $scripts -OutputDirectory "$root/rejected-hash"} 'own-code-only'
Check (-not(Test-Path -LiteralPath "$root/rejected-hash")) 'Changed bytecode is refused before writing player files'
[pscustomobject]@{passed=$true;checks=$checks;fixture_root=$root;scope='Synthetic package files only; no game or installation'}|ConvertTo-Json

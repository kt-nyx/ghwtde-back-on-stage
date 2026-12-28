# SPDX-License-Identifier: GPL-3.0-or-later
$ErrorActionPreference='Stop'
$repo=Split-Path -Parent $PSScriptRoot
$install=Join-Path $repo 'tools/Install-Recovery.ps1'
$remove=Join-Path $repo 'tools/Remove-Recovery.ps1'
$root=Join-Path $env:TEMP ('gcr-installer-fixtures-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$env:LOCALAPPDATA=Join-Path $root 'localappdata'
$allowed=@('dinput8.dll','GHWTDEControllerRecovery.ini','DATA/MODS/GHWTDEControllerRecovery/Mod.ini','DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')
$stock=@('GHWT_Definitive.exe','GHWTDE.dll','SDL2.dll')
$script:checks=0
function Check($ok,$message) {if (-not $ok) {throw "FAILED: $message"};$script:checks++}
function WriteFixture($path,$value) { $parent=Split-Path -Parent $path;New-Item -ItemType Directory -Path $parent -Force | Out-Null;[IO.File]::WriteAllText($path,$value) }
function Digest($p) {(Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant()}
function BE([byte[]]$b,[int]$at,[uint32]$v) { $b[$at]=($v -shr 24)-band 255;$b[$at+1]=($v -shr 16)-band 255;$b[$at+2]=($v -shr 8)-band 255;$b[$at+3]=$v-band 255 }
function SyntheticArchives($game,[string]$mode='zero') {
 $qb=[byte[]]::new(64);BE $qb 4 $qb.Length;BE $qb 28 0x00200700;BE $qb 32 0x33f0e829;BE $qb 36 0x59c6b28c;BE $qb 40 48;BE $qb 52 4;BE $qb 56 4;$qb[60]=1;$qb[61]=2;$qb[62]=3;$qb[63]=4
 $pak=[byte[]]::new(64);BE $pak 0 0x12345678;BE $pak 8 $qb.Length;BE $pak 16 0x59c6b28c;BE $pak 32 0x2cb3ef3b
 if($mode -ne 'zero') { BE $pak 4 64 }
 if($mode -eq 'inline') {$pak=[byte[]]($pak+$qb);$pab=[byte[]]::new(0)} else {$pab=$qb}
 $base=Join-Path $game 'DATA/PAK';New-Item -ItemType Directory -Path $base -Force|Out-Null
 [IO.File]::WriteAllBytes((Join-Path $base 'tb.pak.xen'),$pak);[IO.File]::WriteAllBytes((Join-Path $base 'tb.pab.xen'),$pab)
 $hash=[Security.Cryptography.SHA256]::Create();try{$digest=[BitConverter]::ToString($hash.ComputeHash($qb,48,16)).Replace('-','').ToLowerInvariant()}finally{$hash.Dispose()}
 return [pscustomobject]@{schema=1;functions=@([pscustomobject]@{entry_key='59c6b28c';script_key='33f0e829';payload_sha256=$digest;payload_bytes=16})}
}
function NewFixture($name) {
 $game=Join-Path $root "$name/game";$bundle=Join-Path $root "$name/bundle"
 foreach($p in $stock) {WriteFixture (Join-Path $game $p) "SYNTHETIC STOCK $p"}
 foreach($p in $allowed) {WriteFixture (Join-Path $bundle $p) "SYNTHETIC ADDON $p"}
 $proof=SyntheticArchives $game
 $m=[ordered]@{schema=1;product='GHWTDEControllerRecovery';version='test';files=@($allowed|ForEach-Object {[pscustomobject]@{relative_path=$_;sha256=Digest (Join-Path $bundle $_)}});supported_baseline=@($stock|ForEach-Object {[pscustomobject]@{relative_path=$_;sha256=Digest (Join-Path $game $_)}});script_dependencies=$proof}
 [IO.File]::WriteAllText((Join-Path $bundle 'manifest.json'),($m|ConvertTo-Json -Depth 6))
 [pscustomobject]@{game=$game;bundle=$bundle;manifest=$m}
}
function MustFail($work,$pattern) {try {& $work|Out-Null} catch {Check ($_.Exception.Message -match $pattern) "Expected refusal $pattern / $($_.Exception.Message)";return};throw "Expected refusal: $pattern"}
$f=NewFixture 'primary';$receipt=Join-Path $f.game '.controller-recovery-install.json'
$preview=& $install -GameDirectory $f.game -BundleDirectory $f.bundle
Check ($preview.mode -eq 'Preview' -and -not(Test-Path -LiteralPath $receipt)) 'Default install is preview only'
$result=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
Check ($result.mode -eq 'Installed' -and (Test-Path -LiteralPath $receipt)) 'Explicit install creates receipt'
foreach($p in $allowed) {Check ((Digest (Join-Path $f.game $p)) -eq (Digest (Join-Path $f.bundle $p))) "Installed exact allowed file $p"}
$config=Join-Path $f.game 'GHWTDEControllerRecovery.ini';WriteFixture $config 'USER CUSTOM CONFIG'
$result=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
Check ((Get-Content -LiteralPath $config -Raw) -eq 'USER CUSTOM CONFIG') 'Reinstall preserves changed own configuration'
WriteFixture (Join-Path $f.game 'dinput8.dll') 'USER CHANGED DLL'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Owned file was changed'
$before=& $remove -GameDirectory $f.game
Check ($before.mode -eq 'Preview' -and (Test-Path -LiteralPath (Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini'))) 'Removal defaults to preview'
$result=& $remove -GameDirectory $f.game -Remove
Check ($result.retained_changed_files -eq 2) 'Removal preserves both changed owned files'
Check ((Get-Content -LiteralPath $config -Raw) -eq 'USER CUSTOM CONFIG') 'Removal preserves custom config bytes'
Check (-not(Test-Path -LiteralPath (Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini'))) 'Removal deletes unchanged owned file'
foreach($p in $stock) {Check ((Digest (Join-Path $f.game $p)) -eq ($f.manifest.supported_baseline|Where-Object relative_path -eq $p).sha256) "Stock preserved $p"}
Check (((Get-Content -LiteralPath $receipt -Raw|ConvertFrom-Json).files).Count -eq 2) 'Receipt retains only changed files'
$f=NewFixture 'clean';$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
$null=& $remove -GameDirectory $f.game -Remove
Check (-not(Test-Path -LiteralPath (Join-Path $f.game '.controller-recovery-install.json'))) 'Clean removal removes own receipt'
foreach($p in $allowed) {Check (-not(Test-Path -LiteralPath (Join-Path $f.game $p))) "Clean removal exact file $p"}
Check (-not(Test-Path -LiteralPath (Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery'))) 'Clean removal removes exact empty private mod root'
$cycle=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
Check ($cycle.mode -eq 'Installed') 'Clean install-remove-install cycle succeeds'
$f=NewFixture 'conflict';WriteFixture (Join-Path $f.game 'dinput8.dll') 'OTHER MOD'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'not owned'
Check ((Get-Content -LiteralPath (Join-Path $f.game 'dinput8.dll') -Raw) -eq 'OTHER MOD') 'Unowned proxy preserved'
$f=NewFixture 'baseline';WriteFixture (Join-Path $f.game 'GHWTDE.dll') 'WRONG BASELINE'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'baseline'
$f=NewFixture 'unknown-receipt';WriteFixture (Join-Path $f.game '.controller-recovery-install.json') '{"schema":1,"product":"AnotherMod","files":[]}'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Unknown installation receipt'
$f=NewFixture 'traversal';$f.manifest.files[0].relative_path='../outside.dll';[IO.File]::WriteAllText((Join-Path $f.bundle 'manifest.json'),($f.manifest|ConvertTo-Json -Depth 6))
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Invalid or duplicate'
$f=NewFixture 'unknown-private-folder';WriteFixture (Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery/unknown.qb.xen') 'OTHER CONTENTS'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Existing private mod folder is not owned'
Check (-not(Test-Path -LiteralPath (Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini'))) 'Unknown private folder is never activated'
$f=NewFixture 'rollback';$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
$oldDll=Digest (Join-Path $f.game 'dinput8.dll');$oldReceipt=Digest (Join-Path $f.game '.controller-recovery-install.json')
WriteFixture (Join-Path $f.bundle 'dinput8.dll') 'NEW VERSION ADDON DLL';$f.manifest.files[0].sha256=Digest (Join-Path $f.bundle 'dinput8.dll');[IO.File]::WriteAllText((Join-Path $f.bundle 'manifest.json'),($f.manifest|ConvertTo-Json -Depth 6))
$locked=[IO.File]::Open((Join-Path $f.game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini'),[IO.FileMode]::Open,[IO.FileAccess]::Read,[IO.FileShare]::Read)
try {MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'original files restored'} finally {$locked.Dispose()}
Check ((Digest (Join-Path $f.game 'dinput8.dll')) -eq $oldDll) 'Failed upgrade rolls back previously written DLL'
Check ((Digest (Join-Path $f.game '.controller-recovery-install.json')) -eq $oldReceipt) 'Failed upgrade restores receipt exactly'
foreach($mode in @('relative','inline')) {
 $f=NewFixture "layout-$mode";$null=SyntheticArchives $f.game $mode
 $result=& $install -GameDirectory $f.game -BundleDirectory $f.bundle
 Check ($result.mode -eq 'Preview') "Supported archive offset layout $mode"
}
$f=NewFixture 'unrelated-change';$p=Join-Path $f.game 'DATA/PAK/tb.pab.xen';$b=[IO.File]::ReadAllBytes($p);$b[0]=99;[IO.File]::WriteAllBytes($p,$b)
$result=& $install -GameDirectory $f.game -BundleDirectory $f.bundle
Check ($result.mode -eq 'Preview') 'Unrelated QB header change is allowed without whole-entry/archive pins'
$f=NewFixture 'unrelated-function';$p=Join-Path $f.game 'DATA/PAK/tb.pab.xen';$b=[IO.File]::ReadAllBytes($p);$extra=[byte[]]::new(36);BE $extra 0 0x00200700;BE $extra 4 1;BE $extra 8 0x59c6b28c;BE $extra 12 84;BE $extra 24 4;BE $extra 28 4;$extra[32]=99;$b=[byte[]]($b+$extra);BE $b 4 $b.Length;[IO.File]::WriteAllBytes($p,$b);$p=Join-Path $f.game 'DATA/PAK/tb.pak.xen';$b=[IO.File]::ReadAllBytes($p);BE $b 8 100;[IO.File]::WriteAllBytes($p,$b)
$result=& $install -GameDirectory $f.game -BundleDirectory $f.bundle
Check ($result.mode -eq 'Preview') 'An unrelated function in the required QB entry is allowed'
$f=NewFixture 'required-change';$p=Join-Path $f.game 'DATA/PAK/tb.pab.xen';$b=[IO.File]::ReadAllBytes($p);$b[60]=99;[IO.File]::WriteAllBytes($p,$b)
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Required script function changed'
Check (-not(Test-Path -LiteralPath (Join-Path $f.game 'dinput8.dll'))) 'Changed dependency refused before copying any addon'
foreach($fault in @('missing','duplicate','pointer','length','filename','declaredlength','chunked')) {
 $f=NewFixture "fault-$fault";$p=Join-Path $f.game 'DATA/PAK/tb.pab.xen';$b=[IO.File]::ReadAllBytes($p)
 switch($fault){
  missing { BE $b 32 1 }
  duplicate { $copy=[byte[]]$b[28..63];$b=[byte[]]($b+$copy);BE $b 4 $b.Length;BE $b 76 84;$pakpath=Join-Path $f.game 'DATA/PAK/tb.pak.xen';$pak=[IO.File]::ReadAllBytes($pakpath);BE $pak 8 $b.Length;[IO.File]::WriteAllBytes($pakpath,$pak) }
  pointer { BE $b 40 52 }
  length { BE $b 56 999 }
  filename { BE $b 36 1 }
  declaredlength { BE $b 4 28 }
  chunked { $b[0]=67;$b[1]=72;$b[2]=78;$b[3]=75 }
 }
 [IO.File]::WriteAllBytes($p,$b)
 MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle} 'required|Required|CHNK'
}
$f=NewFixture 'preserve-unowned';foreach($p in @('plugins/AutoCalibrationProbe.asi','plugins/SoloQuickplay.probe','DATA/PAK/unrelated.pak.xen')) {WriteFixture (Join-Path $f.game $p) 'USER FILE'}
$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
foreach($p in @('plugins/AutoCalibrationProbe.asi','plugins/SoloQuickplay.probe','DATA/PAK/unrelated.pak.xen')) {Check ((Get-Content -LiteralPath (Join-Path $f.game $p) -Raw) -eq 'USER FILE') "Unrelated file preserved $p"}
$f=NewFixture 'file-invocation'
$tool=Join-Path $f.bundle 'tools/Install-Recovery.ps1'
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $tool)|Out-Null
Copy-Item -LiteralPath $install -Destination $tool
& "$env:WINDIR\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -File $tool -GameDirectory $f.game -Install|Out-Null
Check ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath (Join-Path $f.game '.controller-recovery-install.json'))) 'PowerShell -File resolves its default bundle directory'
$f=NewFixture 'public-example';$example=Join-Path $f.bundle 'GHWTDEControllerRecovery.ini.example';Move-Item -LiteralPath (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini') -Destination $example
Check (-not(Test-Path -LiteralPath (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini'))) 'Public bundle has no active configuration to overwrite during extraction'
$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
$config=Join-Path $f.game 'GHWTDEControllerRecovery.ini';$receipt=Join-Path $f.game '.controller-recovery-install.json';$iniOriginalHash=Digest $config
Check ((Digest $config) -eq (Digest $example)) 'Checked installer creates active configuration from example'
Check (@((Get-Content -LiteralPath $receipt -Raw|ConvertFrom-Json).files).Count -eq 4) 'Public example still uses the four legacy owned targets'
WriteFixture $config 'PUBLIC USER SETTINGS';WriteFixture $example 'NEW RELEASE DEFAULTS';$f.manifest.files[1].sha256=Digest $example;[IO.File]::WriteAllText((Join-Path $f.bundle 'manifest.json'),($f.manifest|ConvertTo-Json -Depth 6))
$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
Check ((Get-Content -LiteralPath $config -Raw) -eq 'PUBLIC USER SETTINGS') 'Public example update preserves active user settings'
Check (((Get-Content -LiteralPath $receipt -Raw|ConvertFrom-Json).files|Where-Object relative_path -eq 'GHWTDEControllerRecovery.ini').sha256 -eq $iniOriginalHash) 'Preserved config retains its original receipt hash for safe removal'
$null=& $remove -GameDirectory $f.game -Remove
Check ((Get-Content -LiteralPath $config -Raw) -eq 'PUBLIC USER SETTINGS') 'Removal after public example upgrade preserves edited settings'
$f=NewFixture 'legacy-to-public';$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install;WriteFixture (Join-Path $f.game 'GHWTDEControllerRecovery.ini') 'LEGACY CUSTOM';Move-Item -LiteralPath (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini') -Destination (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini.example')
$null=& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install
Check ((Get-Content -LiteralPath (Join-Path $f.game 'GHWTDEControllerRecovery.ini') -Raw) -eq 'LEGACY CUSTOM') 'Legacy receipt upgrades through public example source without losing settings'
$f=NewFixture 'example-corrupt';Move-Item -LiteralPath (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini') -Destination (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini.example');WriteFixture (Join-Path $f.bundle 'GHWTDEControllerRecovery.ini.example') 'CORRUPTED'
MustFail {& $install -GameDirectory $f.game -BundleDirectory $f.bundle -Install} 'Bundle file missing or hash mismatch'
Check (-not(Test-Path -LiteralPath (Join-Path $f.game 'dinput8.dll'))) 'Corrupt example is refused before copying runtime assets'
# Exercise the real batch wrapper only against synthetic files. A game path
# containing shell metacharacters remains text passed by Read-Host, not code.
$f=NewFixture 'wrapper & space';New-Item -ItemType Directory -Path (Join-Path $f.bundle 'tools') -Force|Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'Install.cmd') -Destination (Join-Path $f.bundle 'Install.cmd')
Copy-Item -LiteralPath $install -Destination (Join-Path $f.bundle 'tools/Install-Recovery.ps1')
$psi=[Diagnostics.ProcessStartInfo]::new();$psi.FileName=$env:ComSpec;$psi.Arguments='/d /c ""'+(Join-Path $f.bundle 'Install.cmd')+'""';$psi.UseShellExecute=$false;$psi.CreateNoWindow=$true;$psi.RedirectStandardInput=$true;$psi.RedirectStandardOutput=$true;$psi.RedirectStandardError=$true
$inputEncoding=[Console]::InputEncoding
# .NET Framework creates an AutoFlush StreamWriter during Process.Start.
# Use UTF-8 without a BOM before that writer is constructed.
[Console]::InputEncoding=[Text.UTF8Encoding]::new($false)
$proc=[Diagnostics.Process]::Start($psi)
try {
 # GitHub's Windows PowerShell host can give this writer a BOM-emitting
 # encoding. Send encoded bytes without its preamble, as interactive input has
 # no BOM. Closing the base stream avoids the unused writer flushing one.
 $inputBytes=$proc.StandardInput.Encoding.GetBytes($f.game+[Environment]::NewLine+[Environment]::NewLine)
 $proc.StandardInput.BaseStream.Write($inputBytes,0,$inputBytes.Length)
 $proc.StandardInput.BaseStream.Close()
 $output=$proc.StandardOutput.ReadToEnd();$errors=$proc.StandardError.ReadToEnd()
 if(-not $proc.WaitForExit(15000)){ $proc.Kill();throw 'Synthetic installer wrapper timed out' }
 Check ($proc.ExitCode -eq 0 -and (Test-Path -LiteralPath (Join-Path $f.game '.controller-recovery-install.json'))) "Batch wrapper installs a selected synthetic game with spaces and ampersand: $errors $output"
} finally {$proc.Dispose();[Console]::InputEncoding=$inputEncoding}
[pscustomobject]@{passed=$true;checks=$script:checks;fixture_root=$root;scope='Synthetic archive/add-on files only; no game launch or live installation'}|ConvertTo-Json

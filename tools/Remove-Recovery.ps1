# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [Alias('Uninstall')][switch]$Remove
)
# Preview is the default. Changed add-on files are preserved.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$Product = 'GHWTDEControllerRecovery'
$ReceiptName = '.controller-recovery-install.json'
$Allowed = @('dinput8.dll','GHWTDEControllerRecovery.ini','DATA/MODS/GHWTDEControllerRecovery/Mod.ini','DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')
function Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function Under([string]$Base,[string]$Relative) {
    if ($Relative -notin $Allowed -and $Relative -ne $ReceiptName) { throw "Unrecognized relative path: $Relative" }
    $p=[IO.Path]::GetFullPath((Join-Path $Base $Relative))
    if (-not $p.StartsWith($Base.TrimEnd('\')+'\',[StringComparison]::OrdinalIgnoreCase)) { throw "Path outside selected directory: $Relative" }
    $parent=Split-Path -Parent $p
    while ($parent -and $parent.Length -ge $Base.Length) {
        if ((Test-Path -LiteralPath $parent) -and ((Get-Item -LiteralPath $parent -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Refusing redirected directory: $parent" }
        if ($parent -eq $Base) { break }; $parent=Split-Path -Parent $parent
    }
    if ((Test-Path -LiteralPath $p) -and ((Get-Item -LiteralPath $p -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Refusing redirected file: $p" }; return $p
}
function RootPath([string]$Path) {
    $p=[IO.Path]::GetFullPath($Path).TrimEnd('\')
    if (-not (Test-Path -LiteralPath $p -PathType Container)) { throw "Directory does not exist: $p" }; return $p
}
function Stopped {
    $running=@(Get-Process | Where-Object { $_.ProcessName -in @('GHWT_Definitive','GHWT','GHWTDE') })
    if ($running.Count) {
        $description=@($running | ForEach-Object { $exePath='';try {$exePath=$_.Path} catch {};"$($_.ProcessName) PID=$($_.Id) $exePath" }) -join '; '
        throw "Close the game before preview/install/removal: $description"
    }
}
function ReadReceipt([string]$Path) {
    $r=Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    if (-not $r.PSObject.Properties['schema'] -or $r.schema -ne 1 -or -not $r.PSObject.Properties['product'] -or $r.product -ne $Product -or -not $r.PSObject.Properties['files']) { throw 'Unknown installation receipt; refusing to remove unowned files' }
    $seen=@{}
    foreach ($row in @($r.files)) {
        if (-not $row -or -not $row.PSObject.Properties['relative_path'] -or -not $row.PSObject.Properties['sha256']) { throw 'Invalid receipt record' }
        $name=[string]$row.relative_path
        if ($name -notin $Allowed -or $seen.ContainsKey($name) -or [string]$row.sha256 -notmatch '^[0-9a-fA-F]{64}$') { throw "Invalid or duplicate receipt record: $name" }
        $seen[$name]=([string]$row.sha256).ToLowerInvariant()
    };return $seen
}
function SaveReceipt([string]$Path,$Rows) {
    $r=[ordered]@{schema=1;product=$Product;version='retained-modified-files';installed_at_utc=[DateTime]::UtcNow.ToString('o');files=@($Rows)}
    $temp=$Path+'.gcr-tmp-'+[Guid]::NewGuid().ToString('N')
    try { [IO.File]::WriteAllText($temp,($r | ConvertTo-Json -Depth 6),[Text.UTF8Encoding]::new($false));Move-Item -LiteralPath $temp -Destination $Path -Force }
    finally {if (Test-Path -LiteralPath $temp) {Remove-Item -LiteralPath $temp -Force}}
}
function BackupRoot {
    if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is required for rollback storage' }
    $p=Join-Path $env:LOCALAPPDATA ('GHWTDEControllerRecovery/rollback/'+[DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ')+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8))
    New-Item -ItemType Directory -Path $p -Force | Out-Null;return $p
}
function CopyExact([string]$From,[string]$To) {
    $parent=Split-Path -Parent $To
    if (-not (Test-Path -LiteralPath $parent)) {New-Item -ItemType Directory -Path $parent -Force | Out-Null}
    Copy-Item -LiteralPath $From -Destination $To -Force
}
function EmptyOwnDirectory([string]$Path) {
    if ((Test-Path -LiteralPath $Path -PathType Container) -and @(Get-ChildItem -LiteralPath $Path -Force).Count -eq 0) {
        # No recursion; unknown/changed contents always keep their directories.
        [IO.Directory]::Delete($Path,$false)
    }
}

Stopped
$game=RootPath $GameDirectory;$receiptPath=Under $game $ReceiptName
if (-not (Test-Path -LiteralPath $receiptPath -PathType Leaf)) {throw 'No installation receipt; refusing to remove unowned files'}
$old=ReadReceipt $receiptPath
$plan=@();$remaining=@();$removeFiles=@()
foreach ($relative in $Allowed) {
    if (-not $old.ContainsKey($relative)) {continue}
    $p=Under $game $relative
    if (-not (Test-Path -LiteralPath $p)) {$action='Already absent'}
    elseif (-not (Test-Path -LiteralPath $p -PathType Leaf)) {throw "Owned target is not a file: $relative"}
    elseif ((Hash $p) -eq $old[$relative]) {$action='Remove unchanged owned file';$removeFiles+=$relative}
    else {$action='Preserve changed file';$remaining+=[pscustomobject]@{relative_path=$relative;sha256=$old[$relative]}}
    $plan+=[pscustomobject]@{relative_path=$relative;action=$action}
}
if (-not $Remove) {[pscustomobject]@{mode='Preview';game_directory=$game;files=$plan;note='No files changed. Use -Remove to apply.'};return}
Stopped
$backup=BackupRoot;CopyExact $receiptPath (Join-Path $backup $ReceiptName)
foreach ($relative in $removeFiles) {CopyExact (Under $game $relative) (Join-Path $backup $relative)}
$removed=[Collections.Generic.List[string]]::new()
try {
    foreach ($relative in $removeFiles) {
        $p=Under $game $relative
        if ((Hash $p) -ne $old[$relative]) {throw "File changed after preview; refusing removal: $relative"}
        $removed.Add($relative);Remove-Item -LiteralPath $p -Force
    }
    if ($remaining.Count) {SaveReceipt $receiptPath $remaining}
    else {
        Remove-Item -LiteralPath $receiptPath -Force
        EmptyOwnDirectory (Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen'))
        EmptyOwnDirectory (Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini'))
    }
} catch {
    $originalFailure=$_;$restoreFailures=@()
    foreach ($relative in $removed) {try {$saved=Join-Path $backup $relative;$target=Under $game $relative;if (-not (Test-Path -LiteralPath $target -PathType Leaf) -or (Hash $target) -ne (Hash $saved)) {CopyExact $saved $target}} catch {$restoreFailures+=$_.Exception.Message}}
    try {CopyExact (Join-Path $backup $ReceiptName) $receiptPath} catch {$restoreFailures+=$_.Exception.Message}
    if ($restoreFailures.Count) {throw "Removal failed: $($originalFailure.Exception.Message). Rollback needs attention: $($restoreFailures -join '; '). Backup: $backup"}
    throw "Removal failed and original files restored: $($originalFailure.Exception.Message). Backup: $backup"
}
[pscustomobject]@{mode='Removed';game_directory=$game;files=$plan;rollback_directory=$backup;retained_changed_files=$remaining.Count;note='Only unchanged receipt-owned files and exact empty own mod directories removed; unrelated data preserved.'}

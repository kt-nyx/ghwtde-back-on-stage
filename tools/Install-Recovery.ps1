# SPDX-License-Identifier: GPL-3.0-or-later
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameDirectory,
    [string]$BundleDirectory = '',
    [switch]$Install
)
# Preview is the default. This script never starts or controls the game.
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $BundleDirectory) { $BundleDirectory = Split-Path -Parent $PSScriptRoot }
$Product = 'GHWTDEControllerRecovery'
$ReceiptName = '.controller-recovery-install.json'
$Allowed = @('dinput8.dll','GHWTDEControllerRecovery.ini','DATA/MODS/GHWTDEControllerRecovery/Mod.ini','DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')
function Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function Under([string]$Base,[string]$Relative) {
    if ($Relative -notin $Allowed -and $Relative -notin @('GHWTDEControllerRecovery.ini.example','GHWT_Definitive.exe','GHWTDE.dll','SDL2.dll','DATA/PAK/tb.pak.xen','DATA/PAK/tb.pab.xen',$ReceiptName)) { throw "Unrecognized relative path: $Relative" }
    $p = [IO.Path]::GetFullPath((Join-Path $Base $Relative))
    if (-not $p.StartsWith($Base.TrimEnd('\') + '\',[StringComparison]::OrdinalIgnoreCase)) { throw "Path outside selected directory: $Relative" }
    $parent = Split-Path -Parent $p
    while ($parent -and $parent.Length -ge $Base.Length) {
        if (Test-Path -LiteralPath $parent) {
            if ((Get-Item -LiteralPath $parent -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw "Refusing redirected directory: $parent" }
        }
        if ($parent -eq $Base) { break }; $parent = Split-Path -Parent $parent
    }
    if ((Test-Path -LiteralPath $p) -and ((Get-Item -LiteralPath $p -Force).Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Refusing redirected file: $p" }
    return $p
}
function RootPath([string]$Path) {
    $p = [IO.Path]::GetFullPath($Path).TrimEnd('\')
    if (-not (Test-Path -LiteralPath $p -PathType Container)) { throw "Directory does not exist: $p" }; return $p
}
function Stopped {
    $running = @(Get-Process | Where-Object { $_.ProcessName -in @('GHWT_Definitive','GHWT','GHWTDE') })
    if ($running.Count) {
        $description = @($running | ForEach-Object { $exePath = ''; try { $exePath = $_.Path } catch {}; "$($_.ProcessName) PID=$($_.Id) $exePath" }) -join '; '
        throw "Close the game before preview/install/removal: $description"
    }
}
function Records($Rows,[string[]]$Expected,[bool]$Exact) {
    $seen = @{}
    foreach ($row in @($Rows)) {
        if (-not $row -or -not $row.PSObject.Properties['relative_path'] -or -not $row.PSObject.Properties['sha256']) { throw 'Invalid manifest/receipt file record' }
        $name = [string]$row.relative_path
        if ($name -notin $Expected -or $seen.ContainsKey($name) -or [string]$row.sha256 -notmatch '^[0-9a-fA-F]{64}$') { throw "Invalid or duplicate file record: $name" }
        $seen[$name] = ([string]$row.sha256).ToLowerInvariant()
    }
    if ($Exact -and $seen.Count -ne $Expected.Count) { throw 'Manifest must list every expected file exactly once' }; return $seen
}
function ReadReceipt([string]$Path) {
    $r = Get-Content -LiteralPath $Path -Raw | ConvertFrom-Json
    if (-not $r.PSObject.Properties['schema'] -or $r.schema -ne 1 -or -not $r.PSObject.Properties['product'] -or $r.product -ne $Product -or -not $r.PSObject.Properties['files']) { throw 'Unknown installation receipt; refusing to claim existing files' }
    return Records $r.files $Allowed $false
}
function SaveReceipt([string]$Path,$Rows,[string]$Version) {
    $r = [ordered]@{schema=1;product=$Product;version=$Version;installed_at_utc=[DateTime]::UtcNow.ToString('o');files=@($Rows)}
    $temp = $Path + '.gcr-tmp-' + [Guid]::NewGuid().ToString('N')
    try { [IO.File]::WriteAllText($temp,($r | ConvertTo-Json -Depth 6),[Text.UTF8Encoding]::new($false)); Move-Item -LiteralPath $temp -Destination $Path -Force }
    finally { if (Test-Path -LiteralPath $temp) { Remove-Item -LiteralPath $temp -Force } }
}
function BackupRoot {
    if (-not $env:LOCALAPPDATA) { throw 'LOCALAPPDATA is required for rollback storage' }
    $p = Join-Path $env:LOCALAPPDATA ('GHWTDEControllerRecovery/rollback/' + [DateTime]::UtcNow.ToString('yyyyMMddTHHmmssfffffffZ') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
    New-Item -ItemType Directory -Path $p -Force | Out-Null; return $p
}
function CopyExact([string]$From,[string]$To) {
    $parent = Split-Path -Parent $To
    if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Path $parent -Force | Out-Null }
    Copy-Item -LiteralPath $From -Destination $To -Force
}
function BundleSource([string]$Base,[string]$Relative) {
    # Public ZIPs carry an example, so extracting an update cannot overwrite a
    # user's active settings. Older checked-install bundles still work.
    if ($Relative -eq 'GHWTDEControllerRecovery.ini') {
        $example=Under $Base 'GHWTDEControllerRecovery.ini.example'
        if (Test-Path -LiteralPath $example) { return $example }
    }
    return Under $Base $Relative
}
function EmptyOwnDirectory([string]$Path) {
    if ((Test-Path -LiteralPath $Path -PathType Container) -and @(Get-ChildItem -LiteralPath $Path -Force).Count -eq 0) {
        # Atomic nonrecursive deletion: a newly arrived child makes this fail.
        [IO.Directory]::Delete($Path,$false)
    }
}

# Verify only the stock functions used by the add-on. Other archive entries and
# other functions may change. This reader uses the .NET runtime shipped with
# Windows PowerShell; installing the add-on does not require Node or QBC.
function VerifyScriptDependencies($Proof,[string]$PakPath,[string]$PabPath) {
    if (-not $Proof -or -not $Proof.PSObject.Properties['schema'] -or $Proof.schema -ne 1 -or -not $Proof.PSObject.Properties['functions']) { throw 'Missing or unsupported script dependency proof' }
    $rows=@($Proof.functions)
    if (-not $rows.Count -or $rows.Count -gt 256) { throw 'Invalid script dependency count' }
    $seen=@{}
    foreach($row in $rows) {
        foreach($name in @('entry_key','script_key','payload_sha256','payload_bytes')) { if (-not $row.PSObject.Properties[$name]) { throw "Missing script dependency field: $name" } }
        $id=([string]$row.entry_key)+':'+([string]$row.script_key)
        if ([string]$row.entry_key -notmatch '^[0-9a-fA-F]{8}$' -or [string]$row.script_key -notmatch '^[0-9a-fA-F]{8}$' -or [string]$row.payload_sha256 -notmatch '^[0-9a-fA-F]{64}$' -or $seen.ContainsKey($id) -or [double]$row.payload_bytes -ne [int]$row.payload_bytes -or [int]$row.payload_bytes -lt 12 -or [int]$row.payload_bytes -gt 16777216) { throw "Invalid or duplicate script dependency: $id" }
        $seen[$id]=$true
    }
    if (-not ('GcrScriptDependenciesV1' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.IO;
using System.Collections.Generic;
using System.Security.Cryptography;
public sealed class GcrScriptDependenciesV1 {
    sealed class Entry { public uint Key; public long Offset, Length, Header; }
    readonly byte[] pak, pab; readonly List<Entry> entries = new List<Entry>();
    readonly bool split, zero; readonly long pabStart;
    static uint U(byte[] b,long p) {
        if(p<0 || p>b.LongLength-4) throw new InvalidDataException("Truncated archive integer");
        int i=(int)p; return ((uint)b[i]<<24)|((uint)b[i+1]<<16)|((uint)b[i+2]<<8)|b[i+3];
    }
    static byte[] Read(string path) {
        var f=new FileInfo(path);
        if(!f.Exists || f.Length>536870912) throw new InvalidDataException("Missing or oversized script archive");
        byte[] b=File.ReadAllBytes(path);
        if(b.Length>=4 && U(b,0)==0x43484e4b) throw new InvalidDataException("CHNK-compressed archives are unsupported by this recovery build");
        return b;
    }
    public GcrScriptDependenciesV1(string pakPath,string pabPath) {
        pak=Read(pakPath); bool end=false;
        for(long at=0;at<=Math.Min(pak.LongLength,16777216)-32;) {
            uint type=U(pak,at);
            if(type==0x2cb3ef3b || type==0xb524565f) {end=true;break;}
            if(entries.Count>=65536) throw new InvalidDataException("Too many archive entries");
            entries.Add(new Entry {Key=U(pak,at+16),Offset=U(pak,at+4),Length=U(pak,at+8),Header=at});
            at+=((U(pak,at+28)&0x20)!=0)?192:32;
        }
        if(!end || entries.Count==0) throw new InvalidDataException("Invalid script archive table");
        long first=entries[0].Offset; zero=first==0; split=zero;
        foreach(var e in entries) if(e.Header+e.Offset+e.Length>pak.LongLength) split=true;
        pabStart=first==0?pak.LongLength:first;
        if(split) {
            if(pabStart>pak.LongLength) throw new InvalidDataException("Invalid split archive start");
            pab=Read(pabPath);
        }
        foreach(var e in entries) {
            long p=zero?pabStart+e.Offset:e.Header+e.Offset;
            long limit=split?pabStart+pab.LongLength:pak.LongLength;
            if(p<0 || e.Length<0 || p>limit-e.Length) throw new InvalidDataException("Script archive entry is out of bounds");
        }
    }
    public void Verify(string entryKey,string scriptKey,string hash,int expectedBytes) {
        uint ek=Convert.ToUInt32(entryKey,16), sk=Convert.ToUInt32(scriptKey,16);
        Entry selected=null;
        foreach(var e in entries) if(e.Key==ek) {if(selected!=null) throw new InvalidDataException("Duplicate required script archive entry "+entryKey);selected=e;}
        if(selected==null) throw new InvalidDataException("Missing required script archive entry "+entryKey);
        if(selected.Length>16777216) throw new InvalidDataException("Oversized required script entry "+entryKey);
        long p=zero?pabStart+selected.Offset:selected.Header+selected.Offset;
        byte[] source=pak;
        if(split && !zero && p<pabStart && selected.Length>pabStart-p) throw new InvalidDataException("Required script entry crosses archive boundary");
        if(split && p>=pabStart) {source=pab;p-=pabStart;}
        if(p<0 || p>source.LongLength-selected.Length) throw new InvalidDataException("Required script entry crosses archive boundary");
        if(selected.Length<28) throw new InvalidDataException("Truncated required QB header");
        long length=U(source,p+4);
        if(length<28 || length>selected.Length) throw new InvalidDataException("Invalid required QB length");
        int found=0;
        for(long at=28;at<=length-20;at+=4) {
            long q=p+at;
            if(U(source,q)!=0x00200700 || U(source,q+4)!=sk) continue;
            if(U(source,q+8)!=ek) throw new InvalidDataException("Required function filename mismatch "+scriptKey);
            found++;
            if(found!=1 || U(source,q+12)!=at+20 || U(source,q+16)!=0 || at+32>length) throw new InvalidDataException("Invalid or duplicate required function "+scriptKey);
            long body=q+20, raw=U(source,body+4), stored=U(source,body+8), bytes=12+stored;
            if(raw==0 || stored==0 || stored>raw || raw>16777216 || bytes!=expectedBytes || at+20+bytes>length) throw new InvalidDataException("Invalid required function length "+scriptKey);
            using(var sha=SHA256.Create()) {
                string actual=BitConverter.ToString(sha.ComputeHash(source,(int)body,(int)bytes)).Replace("-","").ToLowerInvariant();
                if(!String.Equals(actual,hash,StringComparison.OrdinalIgnoreCase)) throw new InvalidDataException("Required script function changed: "+entryKey+":"+scriptKey);
            }
        }
        if(found!=1) throw new InvalidDataException("Missing required script function "+entryKey+":"+scriptKey);
    }
}
'@
    }
    $archive=[GcrScriptDependenciesV1]::new($PakPath,$PabPath)
    foreach($row in $rows) { $archive.Verify([string]$row.entry_key,[string]$row.script_key,[string]$row.payload_sha256,[int]$row.payload_bytes) }
}

Stopped
$game = RootPath $GameDirectory; $bundle = RootPath $BundleDirectory
$manifestPath = Join-Path $bundle 'manifest.json'
$m = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
if (-not $m.PSObject.Properties['schema'] -or $m.schema -ne 1 -or -not $m.PSObject.Properties['product'] -or $m.product -ne $Product -or -not $m.PSObject.Properties['version']) { throw 'Unknown bundle manifest' }
$files = Records $m.files $Allowed $true
$baselinePaths = @('GHWT_Definitive.exe','GHWTDE.dll','SDL2.dll')
$baseline = Records $m.supported_baseline $baselinePaths $true
foreach ($relative in $baselinePaths) { $p = Under $game $relative; if (-not (Test-Path -LiteralPath $p -PathType Leaf) -or (Hash $p) -ne $baseline[$relative]) { throw "Unsupported or missing game baseline: $relative" } }
if (-not $m.PSObject.Properties['script_dependencies']) { throw 'Missing script dependency proof' }
VerifyScriptDependencies $m.script_dependencies (Under $game 'DATA/PAK/tb.pak.xen') (Under $game 'DATA/PAK/tb.pab.xen')
foreach ($relative in $Allowed) { $p = BundleSource $bundle $relative; if (-not (Test-Path -LiteralPath $p -PathType Leaf) -or (Hash $p) -ne $files[$relative]) { throw "Bundle file missing or hash mismatch: $relative" } }
$receiptPath = Under $game $ReceiptName
if ((Test-Path -LiteralPath $receiptPath) -and -not (Test-Path -LiteralPath $receiptPath -PathType Leaf)) { throw 'Installation receipt path is not a file' }
$hadReceipt = Test-Path -LiteralPath $receiptPath -PathType Leaf
$old = @{}; if ($hadReceipt) { $old = ReadReceipt $receiptPath }
$privateRoot = Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini')
$scriptsDirectory = Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')
$newPrivateRoot = -not (Test-Path -LiteralPath $privateRoot)
$newScriptsDirectory = -not (Test-Path -LiteralPath $scriptsDirectory)
if ((Test-Path -LiteralPath $privateRoot) -and -not (Test-Path -LiteralPath $privateRoot -PathType Container)) { throw 'Private mod root is not a directory' }
if ((Test-Path -LiteralPath $privateRoot) -and -not $hadReceipt) { throw 'Existing private mod folder is not owned by a valid receipt; refusing to activate unknown contents' }
$plan = @(); $rows = @()
foreach ($relative in $Allowed) {
    $target = Under $game $relative
    $exists = Test-Path -LiteralPath $target
    if ($exists -and -not (Test-Path -LiteralPath $target -PathType Leaf)) { throw "Target is not a file: $relative" }
    if ($exists -and -not $old.ContainsKey($relative)) { throw "Existing target is not owned by a valid receipt: $relative" }
    $preserve = $exists -and $relative -eq 'GHWTDEControllerRecovery.ini'
    if ($exists -and -not $preserve -and (Hash $target) -ne $old[$relative]) { throw "Owned file was changed; refusing overwrite: $relative" }
    $action = 'Install'; if ($preserve) { $action='Preserve current configuration' } elseif ($exists) { $action='Upgrade/repair owned file' }
    $plan += [pscustomobject]@{relative_path=$relative;action=$action}
    $recordHash = $files[$relative]; if ($preserve) { $recordHash=$old[$relative] }
    $rows += [pscustomobject]@{relative_path=$relative;sha256=$recordHash}
}
if (-not $Install) { [pscustomobject]@{mode='Preview';game_directory=$game;files=$plan;note='No files changed. Use -Install to apply.'}; return }
Stopped
$backup = BackupRoot
# Back up only receipt-owned add-on files and our receipt, never stock game data.
foreach ($relative in $old.Keys) { $p=Under $game $relative; if (Test-Path -LiteralPath $p -PathType Leaf) { CopyExact $p (Join-Path $backup $relative) } }
if ($hadReceipt) { CopyExact $receiptPath (Join-Path $backup $ReceiptName) }
$touched = [Collections.Generic.List[string]]::new()
try {
    foreach ($item in $plan) {
        if ($item.action -eq 'Preserve current configuration') { continue }
        $relative=$item.relative_path; $touched.Add($relative)
        CopyExact (BundleSource $bundle $relative) (Under $game $relative)
        if ((Hash (Under $game $relative)) -ne $files[$relative]) { throw "Installed file hash mismatch: $relative" }
    }
    SaveReceipt $receiptPath $rows ([string]$m.version)
} catch {
    $originalFailure = $_
    $restoreFailures = @()
    foreach ($relative in $touched) {
        try { $saved=Join-Path $backup $relative; $target=Under $game $relative
            if (Test-Path -LiteralPath $saved -PathType Leaf) { if (-not (Test-Path -LiteralPath $target -PathType Leaf) -or (Hash $target) -ne (Hash $saved)) { CopyExact $saved $target } }
            elseif (Test-Path -LiteralPath $target -PathType Leaf) { Remove-Item -LiteralPath $target -Force }
        } catch { $restoreFailures += $_.Exception.Message }
    }
    try { if ($hadReceipt) { CopyExact (Join-Path $backup $ReceiptName) $receiptPath } elseif (Test-Path -LiteralPath $receiptPath -PathType Leaf) { Remove-Item -LiteralPath $receiptPath -Force } } catch { $restoreFailures += $_.Exception.Message }
    try {
        if ($newScriptsDirectory) { EmptyOwnDirectory (Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Scripts/GHWTDEControllerRecovery.qb.xen')) }
        if ($newPrivateRoot) { EmptyOwnDirectory (Split-Path -Parent (Under $game 'DATA/MODS/GHWTDEControllerRecovery/Mod.ini')) }
    } catch { $restoreFailures += ('New empty directory could not be removed: '+$_.Exception.Message) }
    if ($restoreFailures.Count) { throw "Install failed: $($originalFailure.Exception.Message). Rollback needs attention: $($restoreFailures -join '; '). Backup: $backup" }
    throw "Install failed and original files restored: $($originalFailure.Exception.Message). Backup: $backup"
}
[pscustomobject]@{mode='Installed';game_directory=$game;files=$plan;rollback_directory=$backup;note='Installed for user testing; game was not launched.'}

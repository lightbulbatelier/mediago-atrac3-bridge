# probe_mediago_fileio.ps1
# Inspects your local Sony Media Go (plus Vegas Pro / Sound Forge / ACID Pro if installed)
# for FileIO Plug-Ins, .fio2007-config schemas, and existing ATRAC / AA3 / AT3 DLLs.
$ErrorActionPreference = "SilentlyContinue"

$SearchRoots = @(
    "C:\Program Files (x86)\Sony\Media Go\FileIO Plug-Ins",
    "C:\Program Files (x86)\Sony\Media Go",
    "C:\Program Files (x86)\Sony\Vegas Pro*",
    "C:\Program Files\Sony\Vegas Pro*",
    "C:\Program Files (x86)\Sony\Sound Forge*",
    "C:\Program Files (x86)\Sony\ACID Pro*"
)

Write-Host "============================================================" -ForegroundColor Cyan
Write-Host "  Sony Media Go FileIO Plug-Ins & ATRAC Binary Probe" -ForegroundColor Cyan
Write-Host "============================================================" -ForegroundColor Cyan
Write-Host ""

$ReportPath = Join-Path $PSScriptRoot "mediago_probe_report.txt"
$Lines = @()

function Log([string]$Msg) {
    Write-Host $Msg
    $script:Lines += $Msg
}

Log ("Probe Time: " + (Get-Date -Format "o"))
Log ""

foreach ($Pattern in $SearchRoots) {
    $Matches = Get-Item $Pattern 2>$null
    foreach ($Dir in $Matches) {
        if (-not $Dir.PSIsContainer) { continue }
        Log ("[DIR] " + $Dir.FullName)

        $Configs = Get-ChildItem -Path $Dir.FullName -Recurse -Filter "*.fio2007-config" 2>$null
        foreach ($Cfg in $Configs) {
            Log ("  [FIO-CONFIG] " + $Cfg.FullName)
            $Raw = Get-Content $Cfg.FullName -TotalCount 20 2>$null
            foreach ($Line in $Raw) { Log ("      " + $Line) }
        }

        $AtracDlls = Get-ChildItem -Path $Dir.FullName -Recurse -File 2>$null |
            Where-Object { $_.Name -match "(atrac|at3|aa3|oma|sftrans|openmg|plug)" -and $_.Extension -in @(".dll", ".acm", ".exe") }
        foreach ($Bin in $AtracDlls) {
            # Quick PE machine header read (0x14C = x86, 0x8664 = x64)
            $Arch = "unknown"
            try {
                $Bytes = [System.IO.File]::ReadAllBytes($Bin.FullName)
                if ($Bytes.Length -gt 0x40 -and $Bytes[0] -eq 0x4D -and $Bytes[1] -eq 0x5A) {
                    $PeOffset = [BitConverter]::ToInt32($Bytes, 0x3C)
                    if ($PeOffset + 6 -lt $Bytes.Length) {
                        $Machine = [BitConverter]::ToUInt16($Bytes, $PeOffset + 4)
                        if ($Machine -eq 0x014C) { $Arch = "x86" }
                        elseif ($Machine -eq 0x8664) { $Arch = "x64" }
                    }
                }
            } catch {}
            Log ("  [BINARY:$Arch] " + $Bin.FullName + " (" + [Math]::Round($Bin.Length/1KB, 1) + " KB)")
        }
        Log ""
    }
}

$SysAcm = "C:\Windows\SysWOW64\atrac3.acm"
if (Test-Path $SysAcm) {
    Log ("[SYSTEM-ACM] Found " + $SysAcm)
} else {
    Log "[SYSTEM-ACM] atrac3.acm not present in SysWOW64"
}

$Lines | Set-Content -Path $ReportPath -Encoding UTF8
Write-Host ""
Write-Host "Saved report to: $ReportPath" -ForegroundColor Green

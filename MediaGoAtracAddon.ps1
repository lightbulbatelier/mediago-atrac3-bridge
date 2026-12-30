# MediaGoAtracAddon.ps1 — Sony Media Go PSP AA3 / ATRAC Native Bridge
# Uses psp_at3tool.exe + native C++ aa3_mux_psp.exe (or atracdenc.exe + ea3_mux.py fallback).
param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$InputFiles,
    [switch]$Watch,
    [string]$PresetId = "at3p-128",
    [string]$Container = "aa3",
    [switch]$CopyToPsp = $false
)

$ErrorActionPreference = "Stop"
$ScriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$AddonData = Get-Content (Join-Path $ScriptRoot "presets.json") -Raw | ConvertFrom-Json
$Cfg = $AddonData.config
$Preset = $AddonData.presets | Where-Object { $_.id -eq $PresetId } | Select-Object -First 1
if (-not $Preset) { $Preset = $AddonData.presets[0] }

$Backend = $Cfg.encoderBackend
$Ffmpeg = [Environment]::ExpandEnvironmentVariables($Cfg.ffmpegPath)
$At3Tool = [Environment]::ExpandEnvironmentVariables($Cfg.pspAt3ToolPath)
$Atracdenc = [Environment]::ExpandEnvironmentVariables($Cfg.atracdencPath)
$NativeMux = Join-Path $ScriptRoot "bin\aa3_mux_psp.exe"
$PyMux = Join-Path $ScriptRoot "ea3_mux.py"
$WatchDir = [Environment]::ExpandEnvironmentVariables($Cfg.watchFolder)
$OutDir = [Environment]::ExpandEnvironmentVariables($Cfg.outputFolder)

New-Item -ItemType Directory -Force -Path $WatchDir, $OutDir | Out-Null

function Sanitize-PspName([string]$Name) {
    $clean = $Name -replace '[<>:"/\\|?*]', '_'
    $clean = $clean.Trim().TrimEnd('.')
    if (-not $clean) { $clean = "Untitled" }
    $maxLen = [Math]::Max(12, [int]$Cfg.maxFilenameLength)
    if ($clean.Length -gt $maxLen) { $clean = $clean.Substring(0, $maxLen).Trim() }
    return $clean
}

function Convert-AudioToAa3([string]$FilePath) {
    if (-not (Test-Path $FilePath)) { return }
    $Item = Get-Item $FilePath
    $BaseName = [System.IO.Path]::GetFileNameWithoutExtension($Item.Name)
    $SafeTitle = Sanitize-PspName $BaseName
    $TempDir = Join-Path $env:TEMP ("mediago_aa3_" + [Guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force -Path $TempDir | Out-Null

    $WavTemp = Join-Path $TempDir "$SafeTitle.44k.wav"
    $RawOut = Join-Path $TempDir "$SafeTitle.raw.at3"
    $CoverTemp = Join-Path $TempDir "cover.jpg"

    $Filters = @()
    if ($Cfg.trimSilence) { $Filters += "silenceremove=start_periods=1:start_threshold=-42dB" }
    if ($Cfg.normalization -eq "lufs14") { $Filters += "loudnorm=I=-14:TP=-1.0:LRA=11" }
    elseif ($Cfg.normalization -eq "lufs16") { $Filters += "loudnorm=I=-16:TP=-1.0:LRA=11" }

    $FfmpegArgs = @("-y", "-i", $Item.FullName)
    if ($Container -eq "at3" -and $Cfg.snd0LoopGuard) { $FfmpegArgs += @("-t", "$($Cfg.snd0MaxSeconds)") }
    if ($Filters.Count -gt 0) { $FfmpegArgs += @("-af", ($Filters -join ",")) }
    $FfmpegArgs += @("-ar", "44100", "-ac", "2", "-sample_fmt", "s16", $WavTemp)

    Write-Host "[1/3] Decoding & resampling to 44.1 kHz 16-bit PCM..." -ForegroundColor Cyan
    & $Ffmpeg @FfmpegArgs | Out-Null

    if ($Cfg.embedCoverArt -and $Container -ne "at3") {
        & $Ffmpeg -y -i $Item.FullName -an -vcodec mjpeg -vf "scale=300:-1" $CoverTemp 2>$null | Out-Null
    }

    $FinalName = if ($Container -eq "at3") { "SND0.AT3" } else { "$SafeTitle.$Container" }
    $DestPath = Join-Path $OutDir $FinalName

    if ($Backend -eq "psp_at3tool" -and (Test-Path $At3Tool)) {
        Write-Host "[2/3] Encoding with psp_at3tool.exe ($($Preset.pspAt3ToolArgs))..." -ForegroundColor Cyan
        if ($Container -ne "at3" -and (Test-Path $NativeMux)) {
            $MuxArgs = @("--input", $WavTemp, "--output", $DestPath, "--at3tool", $At3Tool, "--container", $Container, "--codec", $Preset.codec, "--bitrate", "$($Preset.bitrateKbps)", "--title", $BaseName)
            if (Test-Path $CoverTemp) { $MuxArgs += @("--cover", $CoverTemp) }
            & $NativeMux @MuxArgs
        } else {
            & $At3Tool $Preset.pspAt3ToolArgs.Split(" ") $WavTemp $RawOut
            if ($Container -eq "at3") {
                Copy-Item $RawOut $DestPath -Force
            } else {
                & $Cfg.pythonPath $PyMux --input $RawOut --output $DestPath --container $Container --codec $Preset.codec --bitrate $Preset.bitrateKbps --title $BaseName
            }
        }
    } else {
        Write-Host "[2/3] Encoding with atracdenc.exe ($($Preset.atracdencProfile))..." -ForegroundColor Cyan
        & $Atracdenc $Preset.atracdencProfile.Split(" ") -i $WavTemp -o $RawOut
        if (Test-Path $NativeMux -and $Container -ne "at3") {
            & $NativeMux --input $RawOut --output $DestPath --container $Container --codec $Preset.codec --bitrate $Preset.bitrateKbps --title $BaseName
        } else {
            & $Cfg.pythonPath $PyMux --input $RawOut --output $DestPath --container $Container --codec $Preset.codec --bitrate $Preset.bitrateKbps --title $BaseName
        }
    }

    if ($CopyToPsp -and (Test-Path "$($Cfg.pspDriveLetter)\PSP")) {
        $PspMusic = Join-Path "$($Cfg.pspDriveLetter)\" "MUSIC"
        New-Item -ItemType Directory -Force -Path $PspMusic | Out-Null
        Copy-Item $DestPath (Join-Path $PspMusic $FinalName) -Force
        Write-Host "[PSP] Synced -> $PspMusic\$FinalName" -ForegroundColor Green
    }

    Remove-Item -Recurse -Force $TempDir -ErrorAction SilentlyContinue
}

if ($InputFiles -and $InputFiles.Count -gt 0) {
    foreach ($f in $InputFiles) { Convert-AudioToAa3 $f }
    exit 0
}

if ($Watch) {
    Write-Host "Media Go AA3 Bridge watching: $WatchDir -> $OutDir ($($Preset.name), .$Container)" -ForegroundColor Green
    $Watcher = New-Object System.IO.FileSystemWatcher
    $Watcher.Path = $WatchDir
    $Watcher.Filter = "*.*"
    $Watcher.EnableRaisingEvents = $true
    Register-ObjectEvent $Watcher Created -Action {
        $Ext = [System.IO.Path]::GetExtension($Event.SourceEventArgs.FullPath).ToLower()
        if ($Ext -in @(".mp3", ".flac", ".wav", ".m4a", ".ogg", ".wma", ".aac")) {
            Start-Sleep -Seconds 2
            Convert-AudioToAa3 $Event.SourceEventArgs.FullPath
        }
    } | Out-Null
    while ($true) { Start-Sleep -Seconds 1 }
}

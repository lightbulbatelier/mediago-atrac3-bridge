# ATRAC Bridge Native (.aa3) — Sony Media Go & PSP Kit

Built specifically for Windows users running **Sony Media Go 3.2** who want native **`.aa3`** output for **Sony PSP** using **`psp_at3tool.exe`** (or `atracdenc.exe` fallback).

## Why This Kit Has Two Native Layers
You are completely right that **Sony Media Go shares Sony Creative Software's `FileIO Plug-Ins` / `.fio2007-config` architecture** with Vegas Pro, Sound Forge, and ACID Pro. However:
1. Sony never published the private C++ headers/vtable layout for `SfFileIO`, and Media Go 3.2 validates its internal device capability table before showing `ATRAC (.aa3)` inside the built-in transfer dropdown.
2. Rather than guessing binary vtable offsets (which would crash `MediaGo.exe`), this package includes:
   - **Real Native Win32 x86 C++ DLL + CLI (`aa3_psp_plug.dll` & `aa3_mux_psp.exe`)**: Directly invokes your **`psp_at3tool.exe -e -br <kbps>`** and remuxes its RIFF `.at3` output into genuine, unencrypted **OpenMG EA3 `.aa3`** files with UTF-8 ID3v2.3 metadata & album art—**zero Python required**.
   - **Media Go `FileIO Plug-Ins` Probe & Manifest Kit (`probe_mediago_fileio.ps1` + `.fio2007-config`)**: Scans your actual installed `C:\Program Files (x86)\Sony\Media Go\FileIO Plug-Ins` (plus Vegas/Sound Forge/ACID if present) to locate any existing `at3plug.dll` / `atrac3.acm` binaries and dump your build's exact `.fio2007-config` XML schema so any `SfFileIO` shim targets your exact Media Go version.

## Setup Steps (Windows)
1. Drop your **`psp_at3tool.exe`** and **`ffmpeg.exe`** into the `bin\` folder.
2. Run **`build_native_x86.bat`** (requires VS Build Tools x86 *or* MinGW-w64 `i686`) to compile:
   - `bin\aa3_psp_plug.dll` (32-bit x86 matching `MediaGo.exe`)
   - `bin\aa3_mux_psp.exe` (standalone native CLI)
3. Run **`install.bat`** — it verifies binaries, generates **`mediago_probe_report.txt`**, and registers Windows right-click / Send To **Convert to PSP AA3 (Media Go)**.
4. In Sony Media Go: **File → Add/Remove Media from Library** → add `C:\Users\%USERNAME%\Music\PSP_AA3_Ready` so every converted `.aa3` track appears instantly in Media Go ready to drag/sync to your PSP.

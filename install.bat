@echo off
setlocal
set ADDON_DIR=%~dp0
echo ============================================================
echo   ATRAC Bridge Native (.aa3) — Sony Media Go Setup
echo ============================================================
if not exist "%ADDON_DIR%bin" mkdir "%ADDON_DIR%bin"
if not exist "C:\Users\%USERNAME%\Music\MediaGo_AA3_Drop" mkdir "C:\Users\%USERNAME%\Music\MediaGo_AA3_Drop"
if not exist "C:\Users\%USERNAME%\Music\PSP_AA3_Ready" mkdir "C:\Users\%USERNAME%\Music\PSP_AA3_Ready"

echo [1/4] Checking binaries in bin\...
if exist "%ADDON_DIR%bin\psp_at3tool.exe" (echo   OK: bin\psp_at3tool.exe found) else (echo   DROP HERE: bin\psp_at3tool.exe)
if exist "%ADDON_DIR%bin\ffmpeg.exe" (echo   OK: bin\ffmpeg.exe found) else (echo   MISSING: bin\ffmpeg.exe)
if exist "%ADDON_DIR%bin\aa3_mux_psp.exe" (echo   OK: bin\aa3_mux_psp.exe compiled) else (echo   OPTIONAL: Run build_native_x86.bat to compile native DLL/EXE)

echo [2/4] Probing installed Sony Media Go FileIO Plug-Ins...
powershell -NoProfile -ExecutionPolicy Bypass -File "%ADDON_DIR%probe_mediago_fileio.ps1"

echo [3/4] Adding Send To shortcut ("Convert to PSP AA3")...
powershell -NoProfile -Command "$ws = New-Object -ComObject WScript.Shell; $sc = $ws.CreateShortcut(\"$env:APPDATA\Microsoft\Windows\SendTo\Convert to PSP AA3.lnk\"); $sc.TargetPath = 'powershell.exe'; $sc.Arguments = '-ExecutionPolicy Bypass -File \"%ADDON_DIR%MediaGoAtracAddon.ps1\"'; $sc.Save()"

echo [4/4] Registering Explorer right-click menu...
powershell -NoProfile -Command "(Get-Content '%ADDON_DIR%register_context_menu.reg') -replace '%~dp0', ('%ADDON_DIR%' -replace '\\\\','\\\\\\\\') | Set-Content '%TEMP%\aa3_reg.reg'"
reg import "%TEMP%\aa3_reg.reg" >nul 2>&1
del "%TEMP%\aa3_reg.reg" >nul 2>&1

echo.
echo Done. Review mediago_probe_report.txt to inspect your Media Go FileIO Plug-Ins folder.
pause

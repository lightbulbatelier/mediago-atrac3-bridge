@echo off
setlocal
echo ============================================================
echo   Building Native Windows x86 aa3_psp_plug.dll + aa3_mux_psp.exe
echo ============================================================
set OUT=%~dp0bin
if not exist "%OUT%" mkdir "%OUT%"

where cl >nul 2>&1
if %ERRORLEVEL%==0 (
  echo [MSVC] Compiling 32-bit x86 binaries with cl.exe...
  cl /nologo /O2 /LD /std:c++17 "%~dp0native\aa3_psp_plug.cpp" /DEF:"%~dp0native\aa3_psp_plug.def" /Fe:"%OUT%\aa3_psp_plug.dll" /Fo:"%TEMP%\" /link /IMPLIB:"%OUT%\aa3_psp_plug.lib"
  cl /nologo /O2 /std:c++17 "%~dp0native\aa3_mux_psp.cpp" "%OUT%\aa3_psp_plug.lib" /Fe:"%OUT%\aa3_mux_psp.exe" /Fo:"%TEMP%\"
  echo [OK] Built %OUT%\aa3_psp_plug.dll and %OUT%\aa3_mux_psp.exe
  pause
  exit /b 0
)

where i686-w64-mingw32-g++ >nul 2>&1
if %ERRORLEVEL%==0 (
  echo [MinGW-w64 x86] Compiling 32-bit DLL + EXE...
  i686-w64-mingw32-g++ -O2 -std=c++17 -shared -o "%OUT%\aa3_psp_plug.dll" "%~dp0native\aa3_psp_plug.cpp" "%~dp0native\aa3_psp_plug.def" -Wl,--out-implib,"%OUT%\libaa3_psp_plug.a" -static-libgcc -static-libstdc++
  i686-w64-mingw32-g++ -O2 -std=c++17 -o "%OUT%\aa3_mux_psp.exe" "%~dp0native\aa3_mux_psp.cpp" -L"%OUT%" -laa3_psp_plug -static-libgcc -static-libstdc++
  echo [OK] Built %OUT%\aa3_psp_plug.dll and %OUT%\aa3_mux_psp.exe
  pause
  exit /b 0
)

echo [INFO] Neither MSVC cl.exe (x86 Developer Command Prompt) nor i686-w64-mingw32-g++ was found.
echo Install "Desktop development with C++" (VS Build Tools) OR MinGW-w64 i686 and re-run.
echo In the meantime, MediaGoAtracAddon.ps1 + ea3_mux.py works immediately without compiling.
pause

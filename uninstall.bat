@echo off
reg import "%~dp0unregister_context_menu.reg" >nul 2>&1
if exist "%APPDATA%\Microsoft\Windows\SendTo\Convert to PSP AA3.lnk" del "%APPDATA%\Microsoft\Windows\SendTo\Convert to PSP AA3.lnk"
echo Removed Windows shell integration entries.
pause

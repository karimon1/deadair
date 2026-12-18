@echo off
rem SLOPARENA dedicated server. Extra settings can be appended, e.g.: run_server.bat --sv_bots=0
cd /d "%~dp0"
deadair_server.exe --console=1 %*
pause

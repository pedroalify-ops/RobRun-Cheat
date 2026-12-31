@echo off
setlocal
cd /d "%~dp0"
if not defined XYZ_ZIG set "XYZ_ZIG=zig.exe"
powershell -NoProfile -ExecutionPolicy Bypass -File src\build.ps1 -Compiler "%XYZ_ZIG%" -BuildDir "%CD%\build" -Output "%CD%\RREye.exe"
exit /b %errorlevel%

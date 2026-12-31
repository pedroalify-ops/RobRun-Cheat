@echo off
setlocal
set VCVARS=D:\msbuild\VC\Auxiliary\Build\vcvars64.bat
set ZIG=C:\Users\Pedro\Documents\Codex\2026-12-25\contexto-estou-desenvolvendo-um-jogo-no\work\PanelLab\zig-x86_64-windows-0.14.1\zig.exe
set ZINC=C:\Users\Pedro\Documents\Codex\2026-12-25\contexto-estou-desenvolvendo-um-jogo-no\work\PanelLab\zig-x86_64-windows-0.14.1\lib\libc\include\any-windows-any
call "%VCVARS%" >nul 2>&1
if errorlevel 1 exit /b 1
if not exist "%~dp0build\ntoskrnl.lib" (
  lib /nologo /def:"%~dp0ntoskrnl.def" /machine:x64 /out:"%~dp0build\ntoskrnl.lib"
  if errorlevel 1 exit /b 1
)
"%ZIG%" cc -target x86_64-windows-gnu -O2 -g0 -c -DUNICODE -D_UNICODE -DWIN32 -D_WIN64 -I "%ZINC%\ddk" -I "%ZINC%" -o "%~dp0build\rrk.obj" "%~dp0rrk.c"
if errorlevel 1 exit /b 1
link /nologo /DRIVER /NODEFAULTLIB /SUBSYSTEM:NATIVE /ENTRY:DriverEntry /DYNAMICBASE /NXCOMPAT /HIGH_ENTROPY_VA /OUT:"%~dp0build\rrk.sys" /MAP:"%~dp0build\rrk.map" "%~dp0build\rrk.obj" "%~dp0build\ntoskrnl.lib"
if errorlevel 1 exit /b 1
echo rrk.sys built

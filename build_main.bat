@echo off
setlocal EnableExtensions
set "ARG="
if /I "%~1"=="--check" (
  set "ARG=-Check"
) else if not "%~1"=="" (
  echo Usage: build_main.bat [--check] 1>&2
  exit /b 2
)
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\build_main.ps1" %ARG%
exit /b %errorlevel%

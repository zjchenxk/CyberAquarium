@echo off
rem Project-wide PlatformIO entry point.
rem   tools\pio.cmd run               build
rem   tools\pio.cmd run -t upload     flash
rem   tools\pio.cmd device monitor    serial monitor
rem
rem Why this wrapper exists:
rem 1. When launched from Git Bash the environment carries MSYSTEM. Espressif's
rem    idf_tools.py refuses to run in that case ("MSys/Mingw is not supported"),
rem    so the compiler never gets installed on the first build. Clear it here.
rem 2. The Arduino core ships prebuilt libraries with very deep paths. Installed
rem    under C:\Users\<user>\.platformio they exceed Windows' 260-character limit
rem    (WindowsLongPathError), so the core directory is moved to the short D:\pio.
rem (Keep this file ASCII-only: cmd.exe misparses UTF-8 comments under a GBK code page.)
setlocal
set MSYSTEM=
set PLATFORMIO_SETTING_ENABLE_TELEMETRY=No
if not defined PLATFORMIO_CORE_DIR set "PLATFORMIO_CORE_DIR=D:\pio"

rem Right after installing Python the current window may not have it on PATH yet.
where pio >nul 2>nul
if errorlevel 1 set "PATH=%LOCALAPPDATA%\Programs\Python\Python312;%LOCALAPPDATA%\Programs\Python\Python312\Scripts;%PATH%"

cd /d "%~dp0.."
pio %*

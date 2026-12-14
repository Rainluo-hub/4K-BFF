@echo off
setlocal
set "ROOT=%~dp0"
set "QT=D:\anaconda\app\Library"
if not "%RHYTHMFORGE_QT%"=="" set "QT=%RHYTHMFORGE_QT%"

set "EXE=%ROOT%build\RhythmForge.exe"
if not exist "%EXE%" set "EXE=%ROOT%build\RhythmForgeDebug.exe"
if not exist "%EXE%" (
  echo [run] RhythmForge.exe not found. Run build.bat first.
  exit /b 1
)

set "PATH=%QT%\bin;%PATH%"
set "QT_PLUGIN_PATH=%QT%\plugins"
start "" "%EXE%" %*

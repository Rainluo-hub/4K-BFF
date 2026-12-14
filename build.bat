@echo off
setlocal
set "ROOT=%~dp0"
set "BUILD=%ROOT%build"
set "QT=D:\anaconda\app\Library"
set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"

if not exist "%BUILD%" mkdir "%BUILD%"
call "%VCVARS%" >nul
if errorlevel 1 (
  echo [build] Visual Studio environment not found.
  exit /b 1
)
set "PATH=%QT%\bin;%PATH%"
set "QT_PLUGIN_PATH=%QT%\plugins"
if "%RF_CONSOLE%"=="1" (
  set "SUBSYS=/SUBSYSTEM:CONSOLE"
  set "TARGET=RhythmForgeDebug.exe"
) else (
  set "SUBSYS=/SUBSYSTEM:WINDOWS"
  set "TARGET=RhythmForge.exe"
)

cd /d "%BUILD%"

echo [build] running moc...
"%QT%\bin\moc.exe" "..\src\core\ProjectManager.h" -o "moc_ProjectManager.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\audio\AudioEngine.h" -o "moc_AudioEngine.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\ui\ProjectHub.h" -o "moc_ProjectHub.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\ui\ChartCanvas.h" -o "moc_ChartCanvas.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\ui\EditorPage.h" -o "moc_EditorPage.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\ui\PlayPage.h" -o "moc_PlayPage.cpp"
if errorlevel 1 goto :fail
"%QT%\bin\moc.exe" "..\src\ui\MainWindow.h" -o "moc_MainWindow.cpp"
if errorlevel 1 goto :fail

echo [build] compiling...
cl /nologo /EHsc /std:c++17 /MD /O2 /Zi /W1 /utf-8 /D_CRT_SECURE_NO_WARNINGS /DUNICODE /D_UNICODE ^
  /I"%QT%\include\qt" /I"%QT%\include\qt\QtCore" /I"%QT%\include\qt\QtGui" ^
  /I"%QT%\include\qt\QtWidgets" /I"%QT%\include\qt\QtMultimedia" /I"..\src" ^
  "..\src\main.cpp" "..\src\core\Log.cpp" "..\src\core\Models.cpp" "..\src\core\ProjectManager.cpp" ^
  "..\src\audio\AudioEngine.cpp" "..\src\audio\HitSound.cpp" "..\src\ui\Theme.cpp" "..\src\ui\ProjectHub.cpp" ^
  "..\src\ui\ChartCanvas.cpp" "..\src\ui\EditorPage.cpp" "..\src\ui\PlayPage.cpp" ^
  "..\src\ui\MainWindow.cpp" ^
  "moc_ProjectManager.cpp" "moc_AudioEngine.cpp" "moc_ProjectHub.cpp" "moc_ChartCanvas.cpp" ^
  "moc_EditorPage.cpp" "moc_PlayPage.cpp" "moc_MainWindow.cpp" ^
  /Fe"%TARGET%" ^
  /link %SUBSYS% /DEBUG /LIBPATH:"%QT%\lib" ^
  qtmain_conda.lib Qt5Widgets_conda.lib Qt5Gui_conda.lib Qt5Multimedia_conda.lib Qt5Core_conda.lib ^
  user32.lib shell32.lib ole32.lib oleaut32.lib advapi32.lib ws2_32.lib mpr.lib winmm.lib ^
  version.lib shlwapi.lib comdlg32.lib imm32.lib dwmapi.lib uxtheme.lib mfplat.lib mfuuid.lib

if errorlevel 1 goto :fail
echo [build] OK: %BUILD%\%TARGET%
exit /b 0

:fail
echo [build] FAILED
exit /b 1

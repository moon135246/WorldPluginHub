@echo off
setlocal
chcp 65001 >nul
if "%~1"=="" (
    echo Usage: build.cmd ABSOLUTE-OUTPUT-DIRECTORY [test]
    exit /b 2
)
set "OUT=%~f1"
set "SRC=%~dp0"
if not exist "%OUT%\temp" mkdir "%OUT%\temp"
set "TEMP=%OUT%\temp"
set "TMP=%TEMP%"
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%SRC%restore.ps1" "%OUT%"
if errorlevel 1 exit /b 1
for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
if not defined VSROOT exit /b 1
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul
if errorlevel 1 exit /b 1
pushd "%OUT%" || exit /b 1
set "FLAGS=/nologo /std:c++20 /utf-8 /O2 /MT /W4 /EHsc /DUNICODE /D_UNICODE /DNOMINMAX /D_WIN32_WINNT=0x0A00"
rc /nologo /I . /I "%SRC%assets" /fo art.res "%SRC%src\assets.rc"
if errorlevel 1 exit /b 1
set HUB_SOURCES="%SRC%src\web.cpp" "%SRC%src\main.cpp" "%SRC%src\api.cpp" "%SRC%src\panel.cpp" "%SRC%src\paint.cpp" "%SRC%src\overlays.cpp" art.res
set HUB_LIBS=user32.lib gdi32.lib comctl32.lib d2d1.lib dwrite.lib windowscodecs.lib ole32.lib shlwapi.lib shell32.lib version.lib advapi32.lib "sdk\build\native\x64\WebView2LoaderStatic.lib"
cl %FLAGS% /I . /I "sdk\build\native\include" /LD %HUB_SOURCES% /FeWorldPluginHub.dll /link %HUB_LIBS%
if errorlevel 1 exit /b 1
if /i "%~2"=="test" (
    rem Only the separately named test DLL supports simulated failures.
    if not exist "fault" mkdir "fault"
    cl %FLAGS% /DWPH_COMPAT_TEST /I . /I "sdk\build\native\include" /LD %HUB_SOURCES% /Fofault\ /FeWorldPluginHub.Fault.dll /link %HUB_LIBS%
    if errorlevel 1 exit /b 1
    if not exist "audit" mkdir "audit"
    if not exist "web" mkdir "web"
    copy /Y "%SRC%sdk\web\*" "web\" >nul
    copy /Y "%SRC%tools\audit.js" "audit\audit.js" >nul
    echo self.postMessage^('started'^)^;> "audit\worker.js"
    echo ^<!doctype html^>^<meta charset="utf-8"^>^<script src="audit.js"^>^</script^> > "audit\index.html"
    echo private > "audit\private.txt"
    cl %FLAGS% /LD "%SRC%tools\lifetime.cpp" /FeLifetime.dll /link user32.lib gdi32.lib comctl32.lib
    if errorlevel 1 exit /b 1
    cl %FLAGS% /LD "%SRC%sdk\example.cpp" /FeExample.dll /link user32.lib gdi32.lib
    if errorlevel 1 exit /b 1
    cl %FLAGS% /LD "%SRC%sdk\example.cpp" "%SRC%sdk\controls.cpp" "%SRC%sdk\web.cpp" "%SRC%tools\probe.cpp" /FeWorldPluginHub.Test.dll /link user32.lib gdi32.lib comctl32.lib
    if errorlevel 1 exit /b 1
    cl %FLAGS% "%SRC%tools\host.cpp" "%SRC%sdk\controls.cpp" "%SRC%sdk\web.cpp" /FeMonsterHunterWorld.exe /link user32.lib gdi32.lib comctl32.lib
    if errorlevel 1 exit /b 1
    cl %FLAGS% "%SRC%tools\workspace.cpp" /FeWorkspaceTests.exe /link user32.lib
    if errorlevel 1 exit /b 1
)
popd

@echo off
setlocal

set QT_DIR=C:\Qt\Qt5.6.2\5.6\msvc2013_64
set VS_VCVARS=C:\Program Files (x86)\Microsoft Visual Studio 12.0\VC\vcvarsall.bat

if exist "%VS_VCVARS%" call "%VS_VCVARS%" amd64
set PATH=%QT_DIR%\bin;%PATH%

if exist debug\DirectionFindingTcpTool.exe (
    "%QT_DIR%\bin\windeployqt.exe" --debug --compiler-runtime debug\DirectionFindingTcpTool.exe
    if not exist debug\config mkdir debug\config
    copy /Y config\messages.json debug\config\messages.json
)

if exist release\DirectionFindingTcpTool.exe (
    "%QT_DIR%\bin\windeployqt.exe" --release --compiler-runtime release\DirectionFindingTcpTool.exe
    if not exist release\config mkdir release\config
    copy /Y config\messages.json release\config\messages.json
)

endlocal
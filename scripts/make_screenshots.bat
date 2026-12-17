@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0.."
if "%QTDIR%"=="" set "QTDIR=D:\Qt\6.11.2\msvc2022_64"
if "%CONFIG%"=="" set "CONFIG=Debug"
set "EXE=%ROOT%\build\tools\%CONFIG%\ChatScreenshots.exe"
if not exist "%EXE%" (
    echo 未找到 %EXE%，请先运行 scripts\build.bat
    exit /b 1
)
set "QT_QPA_PLATFORM="
set "PATH=%QTDIR%\bin;%PATH%"
echo [ChatRoom] 正在用真实窗口生成实验截图（请勿关闭弹出的窗口）...
"%EXE%" "%ROOT%\docs\screenshots"
if errorlevel 1 exit /b 1
echo 截图已保存到 %ROOT%\docs\screenshots

@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0.."
if "%QTDIR%"=="" set "QTDIR=D:\Qt\6.11.2\msvc2022_64"
if "%CONFIG%"=="" set "CONFIG=Debug"
set "EXE=%ROOT%\build\client\%CONFIG%\ChatClientApp.exe"
if not exist "%EXE%" (
    echo 未找到 %EXE%，请先运行 scripts\build.bat
    exit /b 1
)
set "PATH=%QTDIR%\bin;%PATH%"
start "" "%EXE%"

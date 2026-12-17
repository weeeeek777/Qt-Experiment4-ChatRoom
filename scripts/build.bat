@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0.."
if "%QTDIR%"=="" set "QTDIR=D:\Qt\6.11.2\msvc2022_64"
if "%CONFIG%"=="" set "CONFIG=Debug"

echo [ChatRoom] 配置工程（%CONFIG%，Qt: %QTDIR%）...
cmake -S "%ROOT%" -B "%ROOT%\build" -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="%QTDIR%"
if errorlevel 1 goto :fail

echo [ChatRoom] 编译全部目标...
cmake --build "%ROOT%\build" --config %CONFIG% --parallel
if errorlevel 1 goto :fail

echo [ChatRoom] 编译完成：
echo   服务器：%ROOT%\build\server\%CONFIG%\ChatServerApp.exe
echo   客户端：%ROOT%\build\client\%CONFIG%\ChatClientApp.exe
goto :eof

:fail
echo [ChatRoom] 构建失败，请检查上方输出。
exit /b 1

@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0.."
if "%QTDIR%"=="" set "QTDIR=D:\Qt\6.11.2\msvc2022_64"
if "%CONFIG%"=="" set "CONFIG=Debug"
set "EXE=%ROOT%\build\tests\%CONFIG%\ChatTests.exe"
if not exist "%EXE%" (
    echo 未找到 %EXE%，请先运行 scripts\build.bat
    exit /b 1
)

set "QT_QPA_PLATFORM=offscreen"
set "PATH=%QTDIR%\bin;%PATH%"
if not exist "%ROOT%\docs" mkdir "%ROOT%\docs"

echo [ChatRoom] 运行自动化测试（QtTest 以本机代码页写报告，随后转为 UTF-8）...
"%EXE%" -o "%ROOT%\docs\test_report.raw.txt,txt"
set "TEST_EXIT=%ERRORLEVEL%"

powershell -NoProfile -ExecutionPolicy Bypass -Command "$root = $env:ROOT; $raw = [System.IO.File]::ReadAllText((Join-Path $root 'docs\test_report.raw.txt'), [System.Text.Encoding]::GetEncoding(936)); [System.IO.File]::WriteAllText((Join-Path $root 'docs\test_report.txt'), $raw, [System.Text.UTF8Encoding]::new($false))"
if exist "%ROOT%\docs\test_report.raw.txt" del /q "%ROOT%\docs\test_report.raw.txt"

if "%TEST_EXIT%"=="0" (
    echo [ChatRoom] 全部测试通过，报告：%ROOT%\docs\test_report.txt
) else (
    echo [ChatRoom] 存在失败的测试，退出码 %TEST_EXIT%，请查看 docs\test_report.txt
)
exit /b %TEST_EXIT%

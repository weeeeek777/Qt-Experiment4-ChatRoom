@echo off
chcp 65001 >nul
setlocal
set "ROOT=%~dp0.."
if "%QTDIR%"=="" set "QTDIR=D:\Qt\6.11.2\msvc2022_64"
if "%CONFIG%"=="" set "CONFIG=Debug"
set "DEMO=%ROOT%\build\tools\%CONFIG%\ChatDemo.exe"
set "ENC=%ROOT%\build\tools\%CONFIG%\ChatVideoEncoder.exe"
if not exist "%DEMO%" (
    echo 未找到 %DEMO%，请先运行 scripts\build.bat
    exit /b 1
)
if not exist "%ENC%" (
    echo 未找到 %ENC%（需要 Qt6::Multimedia），无法生成 MP4；请检查 Qt 安装后重新配置工程。
    exit /b 1
)
set "QT_QPA_PLATFORM="
set "PATH=%QTDIR%\bin;%PATH%"
if not exist "%ROOT%\docs" mkdir "%ROOT%\docs"
if not exist "%ROOT%\docs\video_git_log.txt" (
    git -C "%ROOT%" log --oneline --decorate -8 > "%ROOT%\docs\video_git_log.txt"
)
if exist "%ROOT%\docs\demo_frames" rmdir /s /q "%ROOT%\docs\demo_frames"
if exist "%ROOT%\docs\demo_video.new.mp4" del /q "%ROOT%\docs\demo_video.new.mp4"

echo [ChatRoom] 第 1/2 步：驱动真实窗口录制约 50 秒的演示帧（请勿操作鼠标键盘）...
"%DEMO%" "%ROOT%\docs\demo_frames" "%ROOT%\docs\video_git_log.txt"
if errorlevel 1 (
    echo 演示帧录制失败。
    exit /b 1
)

echo [ChatRoom] 第 2/2 步：把演示帧按时间戳编码为 H.264 MP4...
"%ENC%" "%ROOT%\docs\demo_frames" "%ROOT%\docs\demo_video.new.mp4"
if errorlevel 1 (
    echo 视频编码失败，演示帧保留在 docs\demo_frames 便于排查。
    exit /b 1
)
move /y "%ROOT%\docs\demo_video.new.mp4" "%ROOT%\docs\demo_video.mp4" >nul
rmdir /s /q "%ROOT%\docs\demo_frames"
echo 演示视频已生成：%ROOT%\docs\demo_video.mp4

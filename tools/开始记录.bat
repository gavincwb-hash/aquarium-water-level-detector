@echo off
chcp 65001 >nul
cd /d "%~dp0.."
echo ============================================
echo   水位检测器 - 三模式测试记录器
echo ============================================
echo.
set "LABEL="
set /p "LABEL=测试标签（例如 AODO-set1，直接回车=test）: "
if "%LABEL%"=="" set "LABEL=test"
set "DUR="
set /p "DUR=记录多少秒（回车=900，即 15 分钟）: "
if "%DUR%"=="" set "DUR=900"
echo.
echo 开始记录 -> 记录_%LABEL%.csv    %DUR% 秒
echo 测试过程中可以随时在网页上切模式，不用停这个窗口。
echo 按 Ctrl+C 可提前结束。
echo.
python tools\monitor.py "记录_%LABEL%.csv" %DUR% 0.25 "%LABEL%"
echo.
echo 记录结束。分析用:
echo    python tools\analyze.py "记录_%LABEL%.csv" --expect=0
echo.
pause

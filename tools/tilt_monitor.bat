@echo off
REM 直接运行姿态实时监视器（不经过客户端）。运行前请关闭 VoiceStick 客户端。
set PY=C:\Users\Admin\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe
"%PY%" "%~dp0tilt_monitor.py" %*
pause

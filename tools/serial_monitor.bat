@echo off
REM 实时查看设备串口日志（默认 COM24）。可改成 COM3/COM4...
set PORT=%1
if "%PORT%"=="" set PORT=COM24
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0serial_monitor.ps1" -Port %PORT%
pause

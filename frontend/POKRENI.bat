@echo off
cd /d "%~dp0"
where py >nul 2>nul
if errorlevel 1 (
    python local_server.py
) else (
    py -3 local_server.py
)
pause

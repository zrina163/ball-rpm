@echo off
cd /d "%~dp0"
set "PYTHONUTF8=1"
set "PYTHONIOENCODING=utf-8"
chcp 65001 >nul
set "PY=python"
where py >nul 2>nul && set "PY=py -3"
%PY% -c "import bleak" 2>nul
if errorlevel 1 (
 echo Instaliram Bleak u lokalno okruzenje za IMU...
 if not exist ".imu-env\Scripts\python.exe" %PY% -m venv .imu-env
 if not exist ".imu-env\Scripts\python.exe" goto fail
 ".imu-env\Scripts\python.exe" -c "import bleak" 2>nul || ".imu-env\Scripts\python.exe" -m pip install -r requirements.txt
 if errorlevel 1 goto fail
 set "PY=.imu-env\Scripts\python.exe"
)
%PY% imu_windows.py
pause
exit /b
:fail
echo Provjeri Python za Windows i internetsku vezu.
pause

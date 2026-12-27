@echo off
title Rayman Origins: Wii U Edition - Update
cd /d "%~dp0"
if not exist "edition\update.py" (
  echo Extract the whole ZIP file to a folder first, and start this file from there.
  goto end
)
set "PY="
py -3 -c "import sys; sys.exit(sys.version_info < (3, 10))" >nul 2>nul && set "PY=py -3"
if not defined PY python -c "import sys; sys.exit(sys.version_info < (3, 10))" >nul 2>nul && set "PY=python"
if not defined PY (
  echo Python 3.10 or newer is needed. Get it from https://www.python.org/downloads/
  echo Tick "Add python.exe to PATH" when you install it, then start this file again.
  goto end
)
rem One line: the update replaces this file while it runs, and Windows reads it line by line.
%PY% -B edition\update.py & echo. & pause & exit /b
:end
echo.
pause

@echo off
rem For a copy that was built from this repository: gets the newest sources, builds them and starts the editor. The editor calls it too (Settings, Updates).
rem   update.bat            the newest change
rem   update.bat <commit>   only as far as this one (the editor: the last stable version)
cd /d "%~dp0"
ping -n 3 127.0.0.1 >nul
if "%~1"=="" (git pull --ff-only) else (git fetch --tags origin beta && git merge --ff-only %1)
if errorlevel 1 (
  echo.
  echo The sources could not be updated. If you have changed files of the engine: "git stash", then start this again.
  pause
  exit /b 1
)
call build.bat

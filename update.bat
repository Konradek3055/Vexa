@echo off
rem For a copy that was built from this repository: gets the newest sources, builds them and starts the editor. The editor calls it too (Settings, Updates).
cd /d "%~dp0"
ping -n 3 127.0.0.1 >nul
git pull --ff-only
if errorlevel 1 (
  echo.
  echo The sources could not be updated. If you have changed files of the engine: "git stash", then start this again.
  pause
  exit /b 1
)
call build.bat

@echo off
rem The library of the engine (photographed materials, models, skies) is not in this repository: this gets it, about 1.1 GB, each file once.
rem   get_assets.bat                          asks what you want
rem   get_assets.bat all                      everything; or: materials, models, skies (several with spaces)
rem   get_assets.bat all -To D:\Library   into another folder; without it: the folder "library" beside this file
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0tools\get_assets.ps1" %*
if errorlevel 1 (pause & exit /b 1)
if "%~1"=="" pause

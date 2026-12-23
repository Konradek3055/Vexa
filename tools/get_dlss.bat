@echo off
rem The SDK of NVIDIA DLSS for your own build of Vexa. See docs\DLSS.md.
setlocal
cd /d "%~dp0.."
if exist external\dlss\include\nvsdk_ngx.h echo It is already there: %CD%\external\dlss& exit /b 0
echo NVIDIA DLSS has a licence of its own, it is not open source:
echo   https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt
echo In short: only an adult can accept it (or with the consent of a parent or guardian); programs with DLSS show the marks
echo of NVIDIA; NVIDIA is told before a commercial release; the SDK itself is not passed on. docs\DLSS.md says more.
echo.
set /p YES=Have you read the licence and do you accept it? Type yes: 
if /I not "%YES%"=="yes" echo Nothing was fetched.& exit /b 1
git clone --depth 1 --branch v310.9.16 --filter=blob:none --sparse https://github.com/NVIDIA/DLSS external\dlss
if errorlevel 1 exit /b 1
git -C external\dlss sparse-checkout set include lib/Windows_x86_64/x64 lib/Windows_x86_64/rel
if errorlevel 1 exit /b 1
echo.
echo Done. Now the logo of NVIDIA as external\dlss\nvidia-logo.png, from
echo   https://www.nvidia.com/en-us/about-nvidia/legal-info/logo-brand-usage/
echo and then build.bat.

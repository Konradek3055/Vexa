@echo off
rem ============================================================================
rem  Vexa (VX language + VX Engine): builds everything on Windows. Double-click.
rem
rem    build.bat                  Release, then opens the editor
rem    build.bat Debug            a debug build
rem    build.bat Release nostart  does not open the editor
rem
rem  Needs: Visual Studio 2022 or 2026 (or Build Tools) with "Desktop development
rem  with C++" (includes CMake), Git, and internet for the first build.
rem  Result: out\VXEngine\  (vxengine.exe: editor and games, vx.exe: the language)
rem  On Linux: build.sh
rem ============================================================================
setlocal
cd /d "%~dp0"
set CONFIG=Release
rem The compiler speaks English when Visual Studio has its English language pack, whatever the language of Windows is.
set VSLANG=1033
set PreferredUILang=en-US
set DOTNET_CLI_UI_LANGUAGE=en
if /I "%1"=="Debug" set CONFIG=Debug

where cmake >nul 2>nul
if not errorlevel 1 goto havecmake
rem CMake from Visual Studio when it is not on PATH (no parentheses: "(x86)" would break the block)
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto nocmake
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if defined VSDIR set "PATH=%VSDIR%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;%PATH%"
where cmake >nul 2>nul
if not errorlevel 1 goto havecmake
:nocmake
echo CMake not found. Install Visual Studio 2022/2026 with C++ or CMake from cmake.org.
pause
exit /b 1

:havecmake
rem The compiled shaders are in the repository. They are made again here only when a shader was changed and Python is there.
rem (No parentheses round the lines with errorlevel: it would be read too early.)
set "PY="
py -3 -c "import sys" >nul 2>nul
if not errorlevel 1 set "PY=py -3"
if defined PY goto shaders
python -c "import sys" >nul 2>nul
if errorlevel 1 goto shadersdone
set "PY=python"
:shaders
%PY% tools\build_shaders.py --check >nul 2>nul
if not errorlevel 1 goto shadersfresh
echo [0/3] A shader was changed: compiling the shaders...
if not exist build-pc mkdir build-pc
rem They go into the build folder and not into the sources, so that "git pull" finds nothing changed.
%PY% tools\build_shaders.py --out build-pc\shaders_embedded.cpp
if errorlevel 1 echo   The shaders could not be compiled: the engine is built with the ones it has.
goto shadersdone
:shadersfresh
if exist build-pc\shaders_embedded.cpp del /q build-pc\shaders_embedded.cpp
:shadersdone
echo [1/3] Configure (%CONFIG%)...
cmake -S . -B build-pc -DVXE_DESKTOP=ON -A x64
if errorlevel 1 goto failed

echo [2/3] Compile...
cmake --build build-pc --config %CONFIG% --target vxengine vx vxpm --parallel -- /nologo /v:m
if errorlevel 1 goto failed

echo [3/3] Package to out\VXEngine...
if exist out\VXEngine rmdir /s /q out\VXEngine
mkdir out\VXEngine
copy /y build-pc\%CONFIG%\vxengine.exe out\VXEngine\ >nul
copy /y build-pc\%CONFIG%\vx.exe out\VXEngine\ >nul
copy /y build-pc\%CONFIG%\vxpm.exe out\VXEngine >nul
xcopy /e /i /y build-pc\%CONFIG%\examples out\VXEngine\examples >nul
copy /y third_party\LICENCES.txt out\VXEngine\ >nul
if exist docs\README.md xcopy /e /i /y /q docs out\VXEngine\docs >nul
if exist ..\docs\README.md xcopy /e /i /y /q ..\docs out\VXEngine\docs >nul
rem NVIDIA DLSS, when you have added its SDK (docs\DLSS.md)
if not exist external\dlss\include\nvsdk_ngx.h goto withoutdlss
mkdir out\VXEngine\upscalers
copy /y external\dlss\lib\Windows_x86_64\rel\nvngx_dlss.dll out\VXEngine\upscalers\ >nul
copy /y external\dlss\lib\Windows_x86_64\rel\nvngx_dlssg.dll out\VXEngine\upscalers\ >nul
if exist external\dlss\nvidia_logo.png copy /y external\dlss\nvidia_logo.png out\VXEngine\upscalers\ >nul
copy /y external\dlss\LICENSE.txt out\VXEngine\upscalers\NVIDIA-DLSS-LICENSE.txt >nul
:withoutdlss
rem FSR and XeSS for games (about 140 MB, fetched once); without internet the engine uses its own upscaling
if exist tools\upscalers.ps1 powershell -NoProfile -ExecutionPolicy Bypass -File tools\upscalers.ps1 out\VXEngine\upscalers
if errorlevel 1 echo   FSR and XeSS could not be fetched: the upscaling of the engine itself is there.

echo.
echo Done: %CD%\out\VXEngine\vxengine.exe
echo   vxengine.exe                 - editor
echo   vxengine.exe --play game.vxp - run a game
echo   vxengine.exe --api game.vxp  - JSON API for AI tools
echo   vx.exe                       - VX language console
echo   vx.exe program.vx            - run a VX program
if /I not "%2"=="nostart" start "" "%CD%\out\VXEngine\vxengine.exe"
exit /b 0

:failed
echo.
echo Build failed - details above.
pause
exit /b 1

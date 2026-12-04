@echo off
setlocal EnableExtensions DisableDelayedExpansion
rem Build Fairy-Stockfish (large-board engine) and its Win32 GUI with MSVC.
rem If no Visual Studio C++ toolchain is installed, bootstrap Visual Studio Build Tools.

set "ROOT=%~dp0"
if "%ROOT:~-1%"=="\" set "ROOT=%ROOT:~0,-1%"
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSROOT="
set "VCVARS="

rem First accept an already initialized Visual Studio developer prompt.
where cl.exe >nul 2>nul
if not errorlevel 1 if defined VCToolsInstallDir if /i "%VSCMD_ARG_TGT_ARCH%"=="x64" goto :toolchain_ready

call :find_vs
if defined VCVARS goto :activate_vs

echo No Visual Studio C++ build tools were found.
echo Downloading the official Visual Studio Build Tools bootstrapper...
set "BOOTSTRAPPER=%TEMP%\vs_BuildTools.exe"
where curl.exe >nul 2>nul
if not errorlevel 1 (
    curl.exe -fL --retry 3 --output "%BOOTSTRAPPER%" https://aka.ms/vs/17/release/vs_BuildTools.exe
) else (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "try { Invoke-WebRequest -UseBasicParsing 'https://aka.ms/vs/17/release/vs_BuildTools.exe' -OutFile '%BOOTSTRAPPER%'; exit 0 } catch { Write-Error $_; exit 1 }"
)
if errorlevel 1 goto :download_failed
if not exist "%BOOTSTRAPPER%" goto :download_failed

echo Installing the Visual C++ build tools and Windows SDK.
echo The installer may request administrator approval and requires an internet connection.
"%BOOTSTRAPPER%" --quiet --wait --norestart --nocache --add Microsoft.VisualStudio.Workload.VCTools --includeRecommended
if errorlevel 1 (
    echo.
    echo Visual Studio Build Tools installation failed. Run this script again from an
    echo elevated command prompt if the installer could not obtain administrator approval.
    goto :failed
)

call :find_vs
if not defined VCVARS (
    echo Visual Studio Build Tools installation completed, but vcvars64.bat was not found.
    goto :failed
)

:activate_vs
call "%VCVARS%" x64
if errorlevel 1 (
    echo Failed to initialize the Visual Studio x64 C++ environment.
    goto :failed
)
where cl.exe >nul 2>nul
if errorlevel 1 (
    echo cl.exe was not found after initializing Visual Studio.
    goto :failed
)

:toolchain_ready
echo.
echo Using C++ compiler:
where cl.exe
set "OUT=%ROOT%\build\windows"
set "OBJ=%OUT%\obj"
if not exist "%OBJ%" mkdir "%OBJ%"
if errorlevel 1 goto :failed

rem Gather engine sources, leaving out the Python and JavaScript binding entry points.
set "SOURCES="
for /r "%ROOT%\src" %%F in (*.cpp) do call :append_source "%%~fF"
if not defined SOURCES (
    echo No engine C++ source files were found under src\.
    goto :failed
)

pushd "%ROOT%\src"
if errorlevel 1 goto :failed

echo.
echo Building the large-board Fairy-Stockfish engine...
cl.exe /nologo /std:c++17 /O2 /EHsc /MT /DNDEBUG /DWIN32 /D_WINDOWS /DIS_64BIT /DLARGEBOARDS /DNNUE_EMBEDDING_OFF /DNO_PREFETCH /I"%ROOT%\src" /Fo"%OBJ%\\" /Fe"%OUT%\fairy-stockfish-largeboards.exe" %SOURCES%
if errorlevel 1 (
    popd
    echo Engine build failed.
    goto :failed
)
popd

pushd "%ROOT%"
if errorlevel 1 goto :failed
echo.
echo Building the Fairy-Stockfish graphical interface...
cl.exe /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32 /D_WINDOWS /I"%ROOT%\src" /Fe"%OUT%\Fairy-Stockfish-GUI.exe" gui\FairyStockfishGui.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib
if errorlevel 1 (
    popd
    echo GUI build failed.
    goto :failed
)
popd

if exist "%ROOT%\src\variants.ini" copy /y "%ROOT%\src\variants.ini" "%OUT%\variants.ini" >nul
if errorlevel 1 goto :failed

rem MSVC cannot embed the NNUE file. Fetch the engine's declared default network
rem beside the executable when possible; the GUI will select it automatically.
set "NET="
for /f "tokens=3" %%N in ('findstr /c:"EvalFileDefaultName" "%ROOT%\src\evaluate.h"') do set "NET=%%~N"
if defined NET if not exist "%OUT%\%NET%" (
    echo Downloading the default NNUE evaluation network...
    where curl.exe >nul 2>nul
    if not errorlevel 1 curl.exe -fL --retry 2 --output "%OUT%\%NET%" "https://github.com/official-stockfish/networks/raw/master/%NET%"
    if errorlevel 1 del /q "%OUT%\%NET%" >nul 2>nul
    if not exist "%OUT%\%NET%" powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "try { Invoke-WebRequest -UseBasicParsing 'https://github.com/official-stockfish/networks/raw/master/%NET%' -OutFile '%OUT%\%NET%'; exit 0 } catch { Write-Error $_; exit 1 }"
    if not exist "%OUT%\%NET%" echo Warning: NNUE network download failed; the engine can still run without the network.
)

echo.
echo Build complete:
echo   %OUT%\Fairy-Stockfish-GUI.exe
echo   %OUT%\fairy-stockfish-largeboards.exe
echo.
echo The GUI and engine are built side by side. Launch Fairy-Stockfish-GUI.exe.
exit /b 0

:append_source
if /i "%~nx1"=="pyffish.cpp" exit /b 0
if /i "%~nx1"=="ffishjs.cpp" exit /b 0
set "SOURCES=%SOURCES% "%~1""
exit /b 0

:find_vs
set "VSROOT="
set "VCVARS="
if exist "%VSWHERE%" (
    for /f "usebackq tokens=*" %%I in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%I"
)
if defined VSROOT if exist "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" set "VCVARS=%VSROOT%\VC\Auxiliary\Build\vcvars64.bat"
exit /b 0

:download_failed
echo Failed to download the Visual Studio Build Tools installer from Microsoft.
echo Check your internet connection and try again.
:failed
echo.
echo Build did not complete.
pause
exit /b 1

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
set "BUILD_ENGINE=1"
set "BUILD_GUI=1"
set "HAVE_ENGINE=0"
set "HAVE_GUI=0"
if exist "%OUT%\fairy-stockfish-largeboards.exe" set "HAVE_ENGINE=1"
if exist "%OUT%\Fairy-Stockfish-GUI.exe" set "HAVE_GUI=1"

if "%HAVE_ENGINE%%HAVE_GUI%" NEQ "00" call :choose_build
if errorlevel 1 goto :failed
if "%BUILD_ENGINE%%BUILD_GUI%"=="00" exit /b 0

if not exist "%OUT%" mkdir "%OUT%"
if errorlevel 1 goto :failed
if not exist "%OBJ%" mkdir "%OBJ%"
if errorlevel 1 goto :failed

if "%BUILD_ENGINE%"=="1" call :build_engine
if errorlevel 1 goto :failed
if "%BUILD_GUI%"=="1" call :build_gui
if errorlevel 1 goto :failed
if "%BUILD_GUI%"=="1" call :copy_piece_assets
if errorlevel 1 goto :failed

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
echo Requested build steps completed in:
echo   %OUT%
if exist "%OUT%\Fairy-Stockfish-GUI.exe" if exist "%OUT%\fairy-stockfish-largeboards.exe" (
    echo The GUI and engine are both present. Launch Fairy-Stockfish-GUI.exe.
) else (
    echo Note: the GUI and engine are not both present yet; rebuild the missing component to play.
)
exit /b 0

:choose_build
echo.
echo An existing build was found in:
echo   %OUT%
echo   Engine: %HAVE_ENGINE%   GUI: %HAVE_GUI%
echo.
echo What would you like to rebuild?
echo   1. GUI only
echo   2. Engine only
echo   3. Both GUI and engine
echo   4. Cancel
set "BUILD_CHOICE="
set /p "BUILD_CHOICE=Choose 1, 2, 3, or 4: "
if "%BUILD_CHOICE%"=="1" goto :choose_gui
if "%BUILD_CHOICE%"=="2" goto :choose_engine
if "%BUILD_CHOICE%"=="3" goto :choose_both
if "%BUILD_CHOICE%"=="4" goto :choose_cancel
echo Invalid selection.
exit /b 1

:choose_gui
set "BUILD_ENGINE=0"
set "BUILD_GUI=1"
exit /b 0

:choose_engine
set "BUILD_ENGINE=1"
set "BUILD_GUI=0"
exit /b 0

:choose_both
set "BUILD_ENGINE=1"
set "BUILD_GUI=1"
exit /b 0

:choose_cancel
echo Build cancelled.
set "BUILD_ENGINE=0"
set "BUILD_GUI=0"
exit /b 0

:build_engine
rem Gather engine sources, leaving out the Python and JavaScript bindings.
set "SOURCES="
for /r "%ROOT%\src" %%F in (*.cpp) do call :append_source "%%~fF"
if not defined SOURCES (
    echo No engine C++ source files were found under src\.
    exit /b 1
)
pushd "%ROOT%\src"
if errorlevel 1 exit /b 1
echo.
echo Building the large-board Fairy-Stockfish engine...
rem Match the large-board Makefile: searching for magics at startup is very slow.
cl.exe /nologo /std:c++17 /O2 /EHsc /MT /DNDEBUG /DWIN32 /D_WINDOWS /DLARGEBOARDS /DPRECOMPUTED_MAGICS /DNNUE_EMBEDDING_OFF /DNO_PREFETCH /I"%ROOT%\src" /Fo"%OBJ%\\" /Fe"%OUT%\fairy-stockfish-largeboards.staged.exe" %SOURCES% /link /SUBSYSTEM:CONSOLE
set "BUILD_RC=%ERRORLEVEL%"
popd
if not "%BUILD_RC%"=="0" (
    echo Engine build failed.
    exit /b 1
)
call :publish_executable "%OUT%\fairy-stockfish-largeboards.staged.exe" "%OUT%\fairy-stockfish-largeboards.exe" Engine
if errorlevel 1 exit /b 1
exit /b 0

:build_gui
pushd "%ROOT%"
if errorlevel 1 exit /b 1
echo.
echo Building the Fairy-Stockfish graphical interface...
cl.exe /nologo /std:c++17 /O2 /EHsc /MT /utf-8 /DUNICODE /D_UNICODE /DWIN32 /D_WINDOWS /I"%ROOT%\src" /Fe"%OUT%\Fairy-Stockfish-GUI.staged.exe" gui\FairyStockfishGui.cpp /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib msimg32.lib winmm.lib gdiplus.lib
set "BUILD_RC=%ERRORLEVEL%"
popd
if not "%BUILD_RC%"=="0" (
    echo GUI build failed.
    exit /b 1
)
call :publish_executable "%OUT%\Fairy-Stockfish-GUI.staged.exe" "%OUT%\Fairy-Stockfish-GUI.exe" GUI
if errorlevel 1 exit /b 1
exit /b 0

:copy_piece_assets
rem Bundle PNGs and the corresponding source/licence so the GUI works offline.
if not exist "%ROOT%\assets\pieces\cburnett\standard\wK.png" (
    echo Bundled piece artwork is missing.
    exit /b 1
)
xcopy "%ROOT%\assets\pieces\cburnett\*" "%OUT%\assets\pieces\cburnett\" /E /I /Y /Q >nul
if errorlevel 1 (
    echo Failed to copy the bundled piece artwork.
    exit /b 1
)
exit /b 0

:publish_executable
set "STAGED_EXE=%~1"
set "FINAL_EXE=%~2"
set "COMPONENT=%~3"
move /y "%STAGED_EXE%" "%FINAL_EXE%" >nul 2>nul
if not errorlevel 1 exit /b 0
echo.
echo The %COMPONENT% was built, but its old executable appears to be in use.
echo Close every running Fairy-Stockfish GUI or engine window, then press a key to retry.
pause >nul
move /y "%STAGED_EXE%" "%FINAL_EXE%" >nul 2>nul
if not errorlevel 1 exit /b 0
echo Could not replace the old executable.
echo The completed build is still available at:
echo   %STAGED_EXE%
echo Close the application using the old executable and run this script again.
exit /b 1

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

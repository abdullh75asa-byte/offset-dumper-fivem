@echo off
setlocal EnableExtensions EnableDelayedExpansion
chcp 65001 >nul
cd /d "%~dp0"

set "SRC=main.cpp core.cpp resolve.cpp output.cpp"
set "OUT=offset_dumper.exe"
set "LOG=build_log.txt"
set "JSON=build_offsets.json"
set "CFLAGS=/nologo /std:c++17 /utf-8 /O2 /EHsc /MT /W3 /GS /permissive- /Fo:obj\ "
set "LFLAGS=/MACHINE:X64 /SUBSYSTEM:CONSOLE /OPT:REF /OPT:ICF shell32.lib user32.lib advapi32.lib"

set "MODE=%~1"
if /i "%MODE%"=="dump" set "MODE=run"
if /i "%MODE%"=="test" set "MODE=selftest"

if /i "%MODE%"=="help"  goto :usage
if /i "%MODE%"=="clean" goto :clean
if /i "%MODE%"=="selftest" goto :pre
if /i "%MODE%"=="verify" goto :pre
if /i "%MODE%"=="run" goto :pre
if not "%MODE%"=="" goto :usage

:pre
where cl.exe >nul 2>nul
if not errorlevel 1 goto :build

set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSW%" ( echo [X] vswhere.exe not found & goto :fail )

set "VSDIR="
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR ( echo [X] no VS install with x64 toolset & goto :fail )

call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl.exe >nul 2>nul || ( echo [X] cl.exe unavailable after vcvars64 & goto :fail )

:build
if exist "obj" rd /s /q "obj" >nul 2>nul
mkdir "obj" >nul 2>nul
if exist "%OUT%" del /f /q "%OUT%" >nul 2>nul
if exist "%OUT%" ( echo [X] close %OUT% first & goto :fail )

cl %CFLAGS%%SRC% /link %LFLAGS% /OUT:"%OUT%" > "%LOG%" 2>&1
if errorlevel 1 ( echo [X] BUILD FAILED - see %LOG% & type "%LOG%" & goto :fail )
if not exist "%OUT%" ( echo [X] link produced no binary & type "%LOG%" & goto :fail )

del /f /q "obj\*.obj" >nul 2>nul
echo [OK] built %OUT%

if /i "%MODE%"=="run"      goto :dorun
if /i "%MODE%"=="verify"   goto :doverify
if /i "%MODE%"=="selftest" goto :doself
goto :done

:dorun
"%OUT%" --strict
goto :done

:doverify
if not exist "%JSON%" ( echo [X] %JSON% missing & goto :fail )
"%OUT%" verify "%JSON%"
goto :done

:doself
if not exist "%JSON%" ( echo [X] %JSON% missing & goto :fail )
"%OUT%" verify "%JSON%"
if errorlevel 1 ( echo [X] SELFTEST FAILED & goto :fail )
echo [OK] selftest passed
goto :done

:clean
if exist "obj" rd /s /q "obj" >nul 2>nul
del /f /q "%OUT%" "%LOG%" "dumper.log" "%JSON%" "offsets.hpp" >nul 2>nul
echo [OK] clean
goto :done

:usage
echo usage: build.bat [run ^| selftest ^| verify ^| clean]
goto :done

:fail
echo aborted.
pause
exit /b 1

:done
pause
exit /b 0
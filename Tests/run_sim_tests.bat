@echo off
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set OUT=%~dp0..\Intermediate\SimTest
set SRC=%~dp0..\Source\Driftr
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /utf-8 /std:c++20 /O2 /EHsc /MP /I "%SRC%" /Fo"%OUT%\\" /Fe"%OUT%\sim_test.exe" "%~dp0sim_test.cpp" "%SRC%\Sim\DriftSim.cpp" "%SRC%\Sim\Catalogue.cpp" "%SRC%\Sim\Course.cpp" "%SRC%\Sim\Traffic.cpp" >"%OUT%\build.log" || (type "%OUT%\build.log" & exit /b 1)
rem Expressway checks and car checks, one after the other. "sim_test.exe highway" runs only the first
"%OUT%\sim_test.exe" highway & if errorlevel 1 set BAD=1
"%OUT%\sim_test.exe" & if errorlevel 1 set BAD=1
if defined BAD exit /b 1

@echo off
setlocal
for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do set VS=%%i
call "%VS%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
set OUT=%~dp0..\Intermediate\NetTest
set SRC=%~dp0..\Source\Driftr
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /utf-8 /std:c++20 /O2 /GS /W3 /EHsc /MP /I "%SRC%" /Fo"%OUT%\\" /Fe"%OUT%\net_test.exe" "%~dp0net_test.cpp" "%SRC%\Net\NetSocket.cpp" "%SRC%\Net\DriftNet.cpp" "%SRC%\Sim\DriftSim.cpp" "%SRC%\Sim\Catalogue.cpp" "%SRC%\Sim\Course.cpp" "%SRC%\Sim\Traffic.cpp" ws2_32.lib winmm.lib >"%OUT%\build.log" || (type "%OUT%\build.log" & exit /b 1)
pushd "%~dp0..\Server" & go vet . || exit /b 1
go build -o "%OUT%\DriftrServer.exe" . || exit /b 1
rem Four independent parts at once: traffic rules, players and races, traffic as players see it, lobbies
start "" /b cmd /c "go test -count=1 . >"%OUT%\go.log" 2>&1 & echo done>>"%OUT%\go.log""
start "" /b cmd /c ""%OUT%\net_test.exe" "%OUT%\DriftrServer.exe" traffic >"%OUT%\traffic.log" 2>&1 & echo done>>"%OUT%\traffic.log""
start "" /b cmd /c ""%OUT%\net_test.exe" "%OUT%\DriftrServer.exe" lobbies >"%OUT%\lobbies.log" 2>&1 & echo done>>"%OUT%\lobbies.log""
popd
"%OUT%\net_test.exe" "%OUT%\DriftrServer.exe" players
:wait
ping -n 2 127.0.0.1 >nul
findstr /x "done" "%OUT%\go.log" >nul && findstr /x "done" "%OUT%\traffic.log" >nul && findstr /x "done" "%OUT%\lobbies.log" >nul || goto wait
type "%OUT%\lobbies.log" "%OUT%\traffic.log" "%OUT%\go.log"

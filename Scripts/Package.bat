@echo off
rem Builds a standalone game into Build\Windows\Driftr.exe, or into the folder given as the first argument
set OUT=%~1
if "%OUT%"=="" set OUT=%~dp0..\Build
call "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="%~dp0..\Driftr.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -prereqs -archive -archivedirectory="%OUT%" -utf8output -unattended || exit /b 1
rem The server for online games, written in Go, with the browser version inside (made by Scripts/BuildWeb.sh). It has to lie next to Driftr.exe
pushd "%~dp0..\Server"
go build -tags web -trimpath -ldflags "-s -w" -o "%OUT%\Windows\DriftrServer.exe" . || exit /b 1
rem The same server for a rented Linux machine
setlocal
set GOOS=linux
set GOARCH=amd64
set CGO_ENABLED=0
go build -tags web -trimpath -ldflags "-s -w" -o "%OUT%\Windows\DriftrServer-linux" . || exit /b 1
endlocal
popd

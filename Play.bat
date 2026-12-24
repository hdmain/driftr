@echo off
if exist "%~dp0Build\Windows\Driftr.exe" (start "" "%~dp0Build\Windows\Driftr.exe") else (start "" "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe" "%~dp0Driftr.uproject" -game -windowed -ResX=1600 -ResY=900)

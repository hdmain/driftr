@echo off
rem Regenerates /Game/Gen from Scripts/make_assets.py. Set DRIFTR_ONLY=smoke,post to rebuild just some materials.
"C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%~dp0..\Driftr.uproject" -run=pythonscript -script="%~dp0make_assets.py" -unattended -nosplash -nullrhi -stdout

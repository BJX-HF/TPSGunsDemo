@echo off
setlocal
set "GAME=%~dp0Saved\PixelShift\Playable\Windows\LyraGame.exe"
if exist "%~dp0LyraGame.exe" set "GAME=%~dp0LyraGame.exe"
if exist "%GAME%" (
    start "Pixel Shift" "%GAME%" -windowed -ResX=1600 -ResY=900 %*
    exit /b
)
set "EDITOR=E:\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe"
if not exist "%EDITOR%" (
    echo Unreal Engine 5.9 Preview 2 was not found at E:\UE_5.9.
    pause
    exit /b 1
)
start "Pixel Shift" "%EDITOR%" "%~dp0TPSGunsDemo.uproject" /Game/Maps/L_PixelShift -game -windowed -ResX=1600 -ResY=900 -NoLiveCoding %*

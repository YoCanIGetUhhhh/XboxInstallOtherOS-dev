@echo off
cd /d C:\work
echo %date% %time% desktop >> log.txt
pnputil /enum-devices /problem >> log.txt 2>&1
set M=mix
if exist mode.txt set /p M=<mode.txt
start "" powershell -NoProfile -ExecutionPolicy Bypass -File C:\work\work.ps1
if not "%M%"=="none" stress.exe C:\work %M%

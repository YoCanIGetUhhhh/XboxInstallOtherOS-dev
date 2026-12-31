@echo off
cd /d C:\work
echo %date% %time% desktop >> log.txt
start "" powershell -NoProfile -ExecutionPolicy Bypass -File C:\work\work.ps1
stress.exe C:\work\s2 mix

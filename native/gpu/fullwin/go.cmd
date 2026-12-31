@echo off
rem the first start: devices are found and set up, as when Windows is installed
cd /d C:\work
echo %date% %time% first start >> log.txt
ver >> log.txt
for /l %%i in (1,1,6) do (
  ping -n 30 127.0.0.1 >nul
  echo %date% %time% devices with a problem: >> log.txt
  pnputil /enum-devices /problem >> log.txt 2>&1
)
pnputil /enum-devices /connected > devices.txt 2>&1
rem as in the Windows for homes: pages that are not in use are pressed together in memory
sc config SysMain start= auto >nul 2>&1
net start SysMain >nul 2>&1
powershell -NoProfile -Command "Enable-MMAgent -MemoryCompression; Get-MMAgent" >> log.txt 2>&1
rem the same work in the session of the services
schtasks /create /f /tn work0 /sc onstart /ru SYSTEM /tr "C:\work\stress.exe C:\work\s0 mix" >> log.txt 2>&1
rem the second start: work in the session of the screen, too, before anybody signs in
reg add HKLM\SYSTEM\Setup /v SetupType /t REG_DWORD /d 2 /f >nul
reg add HKLM\SYSTEM\Setup /v CmdLine /t REG_SZ /d "cmd.exe /k C:\work\two.cmd" /f >nul
echo %date% %time% restart >> log.txt
shutdown /r /t 3

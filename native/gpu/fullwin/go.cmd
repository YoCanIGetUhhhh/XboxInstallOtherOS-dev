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
net user test Test-12345 /add >> log.txt 2>&1
net localgroup administrators test /add >> log.txt 2>&1
set W="HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon"
reg add %W% /v AutoAdminLogon /t REG_SZ /d 1 /f >nul
reg add %W% /v DefaultUserName /t REG_SZ /d test /f >nul
reg add %W% /v DefaultPassword /t REG_SZ /d Test-12345 /f >nul
reg add %W% /v DefaultDomainName /t REG_SZ /d "%COMPUTERNAME%" /f >nul
reg delete %W% /v AutoLogonSID /f >nul 2>&1
reg delete %W% /v LastUsedUsername /f >nul 2>&1
reg delete %W% /v AutoLogonCount /f >nul 2>&1
net user runneradmin /active:no >> log.txt 2>&1
reg query %W% >> log.txt 2>&1
rem the same work in the session of the services
schtasks /create /f /tn work0 /sc onstart /ru SYSTEM /tr "C:\work\stress.exe C:\work\s0 mix" >> log.txt 2>&1
reg add HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Run /v work /t REG_SZ /d "cmd.exe /k C:\work\work.cmd" /f >nul
reg add HKLM\SOFTWARE\Microsoft\ServerManager /v DoNotOpenServerManagerAtLogon /t REG_DWORD /d 1 /f >nul
reg add HKLM\SYSTEM\Setup /v SetupType /t REG_DWORD /d 0 /f >nul
reg add HKLM\SYSTEM\Setup /v CmdLine /t REG_SZ /d "" /f >nul
echo %date% %time% restart >> log.txt
shutdown /r /t 3

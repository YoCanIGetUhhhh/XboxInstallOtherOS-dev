@echo off
cd /d C:\work
echo %date% %time% second start >> log.txt
schtasks /run /tn work0 >> log.txt 2>&1
start "" powershell -NoProfile -ExecutionPolicy Bypass -File C:\work\work.ps1
start "" stress.exe C:\work\s1 mix
ping -n 1500 127.0.0.1 >nul
echo %date% %time% a user >> log.txt
net user test Test-12345 /add >> log.txt 2>&1
net user test >> log.txt 2>&1
net localgroup administrators test /add >> log.txt 2>&1
set W="HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon"
reg add %W% /v AutoAdminLogon /t REG_SZ /d 1 /f >nul
reg add %W% /v DefaultUserName /t REG_SZ /d test /f >nul
reg add %W% /v DefaultPassword /t REG_SZ /d Test-12345 /f >nul
reg add %W% /v DefaultDomainName /t REG_SZ /d "%COMPUTERNAME%" /f >nul
reg delete %W% /v AutoLogonSID /f >nul 2>&1
reg delete %W% /v LastUsedUsername /f >nul 2>&1
net user runneradmin /active:no >> log.txt 2>&1
reg query %W% >> log.txt 2>&1
reg add HKLM\SOFTWARE\Microsoft\Windows\CurrentVersion\Run /v work /t REG_SZ /d "cmd.exe /k C:\work\work.cmd" /f >nul
reg add HKLM\SOFTWARE\Microsoft\ServerManager /v DoNotOpenServerManagerAtLogon /t REG_DWORD /d 1 /f >nul
reg add HKLM\SYSTEM\Setup /v SetupType /t REG_DWORD /d 0 /f >nul
reg add HKLM\SYSTEM\Setup /v CmdLine /t REG_SZ /d "" /f >nul
echo %date% %time% restart >> log.txt
shutdown /r /t 3

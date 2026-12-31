@echo off
ver
wpeutil disablefirewall >nul 2>&1
echo list disk > X:\d.txt
echo list volume >> X:\d.txt
diskpart /s X:\d.txt
ipconfig | find "IPv4"
for %%d in (C D E F) do if exist %%d:\sources\Winre.wim set W=%%d:
echo files on %W%
mkdir %W%\work 2>nul
set M=heavy
set /p M=<%W%\mode.txt
if "%M%"=="net" (
  wpeutil InitializeNetwork
  ping -n 8 127.0.0.1 >nul
  ipconfig /all > %W%\work\net.txt
  nettest.exe %W%\work\net.txt
  wmic path win32_networkadapter get name,netconnectionstatus,pnpdeviceid >> %W%\work\net.txt 2>&1
  nettest.exe %W%\work\net.txt
  wpeutil shutdown
)
wpeutil createpagefile /path=%W%\pagefile.sys /size=2048
stress.exe %W%\work %M%

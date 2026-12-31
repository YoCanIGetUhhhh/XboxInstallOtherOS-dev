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
stress.exe %W%\work

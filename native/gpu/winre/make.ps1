# Makes winre.img: a disk with the small Windows for repairs of this machine, which starts stress.exe instead of the repair menu
$ErrorActionPreference = 'Continue'
New-Item -ItemType Directory -Force re, mnt | Out-Null
robocopy C:\Recovery\WindowsRE re Winre.wim boot.sdi /B /NJH /NJS | Out-Host; attrib -h -s re\Winre.wim; attrib -h -s re\boot.sdi
dism /English /Get-WimInfo /WimFile:$PWD\re\Winre.wim /Index:1 | Select-String 'Name|Version|Build|Size|Arch'
dism /English /Mount-Wim /WimFile:$PWD\re\Winre.wim /Index:1 /MountDir:$PWD\mnt | Select-Object -Last 1
Get-Content mnt\Windows\System32\winpeshl.ini
Copy-Item stress.exe mnt\Windows\System32\
Copy-Item nettest.exe mnt\Windows\System32\ -ErrorAction SilentlyContinue
[IO.File]::WriteAllText("$PWD\mnt\Windows\System32\winpeshl.ini", "[LaunchApps]`r`n%SYSTEMROOT%\System32\cmd.exe, /k %SYSTEMROOT%\System32\go.cmd`r`n")
[IO.File]::WriteAllText("$PWD\mnt\Windows\System32\go.cmd", ([IO.File]::ReadAllText("$PSScriptRoot\go.cmd").Replace("`r", "").Replace("`n", "`r`n")))
Get-ChildItem mnt\Windows\System32\drivers -Include e1*.sys, intelide.sys, atapi.sys, ataport.sys, storahci.sys, hdaudbus.sys, i8042prt.sys, serial.sys, vio*.sys -Recurse | Select-Object -ExpandProperty Name
dism /English /Unmount-Wim /MountDir:$PWD\mnt /Commit | Select-Object -Last 1
# the disk
$v = "$PWD\winre.vhd"; Remove-Item $v -ErrorAction SilentlyContinue
"create vdisk file=`"$v`" maximum=5200 type=fixed`nselect vdisk file=`"$v`"`nattach vdisk`ncreate partition primary`nactive`nformat fs=ntfs label=WINRE quick`nassign letter=V" | Set-Content -Encoding ascii dp.txt
diskpart /s dp.txt | Select-Object -Last 6
New-Item -ItemType Directory -Force V:\Boot, V:\sources | Out-Null
Copy-Item C:\Windows\Boot\PCAT\bootmgr V:\ -Force; Copy-Item re\boot.sdi V:\Boot\; Copy-Item re\Winre.wim V:\sources\
$m = 'heavy'; if ($env:JOB -match 'MODE=(\w+)') { $m = $Matches[1] }; [IO.File]::WriteAllText('V:\mode.txt', "$m`r`n"); "mode: $m"
$s = 'V:\Boot\BCD'; bcdedit /createstore $s
bcdedit /store $s /create '{ramdiskoptions}'; bcdedit /store $s /set '{ramdiskoptions}' ramdisksdidevice boot; bcdedit /store $s /set '{ramdiskoptions}' ramdisksdipath \Boot\boot.sdi
bcdedit /store $s /create '{bootmgr}'; bcdedit /store $s /set '{bootmgr}' device boot; bcdedit /store $s /set '{bootmgr}' timeout 0
$g = [regex]::Match((bcdedit /store $s /create /d "Small Windows" /application osloader), '\{[0-9a-f-]+\}').Value
foreach ($a in @(@('device', 'ramdisk=[boot]\sources\Winre.wim,{ramdiskoptions}'), @('osdevice', 'ramdisk=[boot]\sources\Winre.wim,{ramdiskoptions}'), @('path', '\windows\system32\boot\winload.exe'), @('systemroot', '\windows'), @('detecthal', 'yes'), @('winpe', 'yes'))) { bcdedit /store $s /set $g $a[0] $a[1] | Out-Null }
bcdedit /store $s /displayorder $g; bcdedit /store $s /default $g; bcdedit /store $s /enum all
Get-ChildItem V:\ -Recurse -Force -File | Select-Object -First 12 | Format-Table FullName, Length
"select vdisk file=`"$v`"`ndetach vdisk" | Set-Content -Encoding ascii dp2.txt; diskpart /s dp2.txt | Select-Object -Last 2
Get-Item $v | Format-Table Name, Length

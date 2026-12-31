# make.ps1 : a disk with a copy of this machine's own Windows (without the programs for developers), which starts in the engine as on a new PC:
# all its devices are new.  First start: go.cmd as part of the setup; then a desktop with a test user that starts work.cmd.
$ErrorActionPreference = 'Continue'; $T = Get-Date
function Say($s) { '{0,5:N0} s  {1}' -f ((Get-Date) - $T).TotalSeconds, $s }
$v = 'D:\full.vhd'; if (-not (Test-Path D:\)) { $v = 'C:\full.vhd' }
# a disk of 18 GB at once, without writing zeros: only the last 512 bytes make it a VHD
$b = 18000 * 1MB; fsutil file createnew $v ($b + 512) | Out-Null; fsutil file setvaliddata $v ($b + 512) | Out-Null; python "$PSScriptRoot\footer.py" $v $b
Set-Content -Encoding ascii dp.txt "select vdisk file=`"$v`"`nattach vdisk`ncreate partition primary`nactive`nformat fs=ntfs label=SYSTEM quick`nassign letter=V"
diskpart /s dp.txt | Select-Object -Last 3; Say 'the disk is there'
$r = (Get-WmiObject -List Win32_ShadowCopy).Create('C:\', 'ClientAccessible'); $d = (Get-WmiObject Win32_ShadowCopy | Where-Object ID -eq $r.ShadowID).DeviceObject; "copy of C: $d"
cmd /c mklink /d C:\shadow "$d\" | Out-Null
$opt = '/E', '/B', '/XJ', '/COPY:DATS', '/MT:16', '/R:0', '/W:0', '/NFL', '/NDL', '/NJH', '/NP'
robocopy C:\shadow\Windows V:\Windows $opt /XD C:\shadow\Windows\WinSxS C:\shadow\Windows\Installer C:\shadow\Windows\assembly C:\shadow\Windows\SoftwareDistribution C:\shadow\Windows\Temp C:\shadow\Windows\Containers C:\shadow\Windows\servicing\LCU C:\shadow\Windows\CbsTemp C:\shadow\Windows\Prefetch C:\shadow\Windows\Logs C:\shadow\Windows\System32\DriverStore\Temp /XF pagefile.sys *.dmp | Select-Object -Last 9; Say 'Windows'
New-Item -ItemType Directory -Force V:\work\s0, V:\work\s1, V:\work\s2, V:\Windows\Temp, V:\Windows\WinSxS, V:\Windows\Logs, V:\Windows\Prefetch, V:\work, V:\ProgramData, V:\Users | Out-Null
foreach ($n in 'Manifests', 'Fusion', 'Catalogs') { robocopy "C:\shadow\Windows\WinSxS\$n" "V:\Windows\WinSxS\$n" $opt | Out-Null }
Get-ChildItem C:\shadow\Windows\WinSxS -Directory | Where-Object Name -match '^(amd64|x86|wow64)_(microsoft\.windows\.(common-controls|gdiplus|isolationautomation|c\.\.-controls|i\.\.utomation)|microsoft\.vc\d+)' | ForEach-Object { robocopy $_.FullName "V:\Windows\WinSxS\$($_.Name)" $opt | Out-Null }; Say 'WinSxS'
foreach ($n in 'Windows', 'Crypto', 'Protect', 'Network', 'User Account Pictures', 'NetFramework', 'Diagnosis', 'Search') { robocopy "C:\shadow\ProgramData\Microsoft\$n" "V:\ProgramData\Microsoft\$n" $opt /MAX:20000000 | Out-Null }
robocopy C:\shadow\Users\Default V:\Users\Default $opt /MAX:2000000 /XD C:\shadow\Users\Default\AppData\Local C:\shadow\Users\Default\AppData\LocalLow .nuget .dotnet .vscode .cargo .rustup node_modules | Out-Null; robocopy C:\shadow\Users\Default\AppData\Local\Microsoft\Windows V:\Users\Default\AppData\Local\Microsoft\Windows $opt /MAX:2000000 | Out-Null
robocopy C:\shadow\Users\Public V:\Users\Public $opt /MAX:2000000 | Out-Null; Say 'data'
foreach ($n in 'Program Files', 'Program Files (x86)') { New-Item -ItemType Directory -Force "V:\$n" | Out-Null; Get-ChildItem "C:\shadow\$n" -Directory -Force | Where-Object Name -match '^(Common Files|Internet Explorer|Windows .*|WindowsApps|ModifiableWindowsApps)$' | ForEach-Object { robocopy $_.FullName "V:\$n\$($_.Name)" $opt /MAX:30000000 | Out-Null } }; Say 'the rest'
Copy-Item stress.exe V:\work\; foreach ($f in 'go.cmd', 'two.cmd', 'work.cmd', 'work.ps1') { [IO.File]::WriteAllText("V:\work\$f", ([IO.File]::ReadAllText("$PSScriptRoot\$f").Replace("`r", "").Replace("`n", "`r`n"))) }
# its settings
reg load HKLM\S V:\Windows\System32\config\SYSTEM | Out-Null
$cs = 'HKLM:\S\ControlSet{0:000}' -f (Get-ItemProperty HKLM:\S\Select).Current; "settings: $cs"
foreach ($s in 'intelide', 'atapi', 'pciide', 'storahci', 'stornvme') { Set-ItemProperty "$cs\Services\$s" Start 0; Remove-Item "$cs\Services\$s\StartOverride" -Recurse -ErrorAction SilentlyContinue }
$off = 0; Get-ChildItem "$cs\Services" | ForEach-Object { $p = $_.GetValue('ImagePath', $null, 'DoNotExpandEnvironmentNames'); if ($p -and $p -notmatch '^"?(\\SystemRoot|system32|%systemroot%|%windir%|\\\?\?\\C:\\Windows|C:\\Windows|System32\\)' ) { Set-ItemProperty $_.PSPath Start 4; $off++ } }
foreach ($s in 'WindowsAzureGuestAgent', 'RdAgent', 'WSearch', 'wuauserv', 'WinDefend', 'WdFilter', 'WdNisDrv', 'WdNisSvc', 'Sense', 'W3SVC', 'WAS', 'docker', 'hns', 'vmcompute', 'vmms') { if (Test-Path "$cs\Services\$s") { Set-ItemProperty "$cs\Services\$s" Start 4 } }; "services that are off: $off"
Remove-Item HKLM:\S\MountedDevices -Recurse -ErrorAction SilentlyContinue
Set-ItemProperty HKLM:\S\Setup SetupType 2; Set-ItemProperty HKLM:\S\Setup CmdLine 'cmd.exe /k C:\work\go.cmd'
Set-ItemProperty "$cs\Control\CrashControl" AutoReboot 1; Set-ItemProperty "$cs\Control\CrashControl" CrashDumpEnabled 3
Set-ItemProperty "$cs\Control\Session Manager\Memory Management" PagingFiles ([string[]]@('C:\pagefile.sys 1024 3000')) -Type MultiString
[gc]::Collect(); Start-Sleep 2; reg unload HKLM\S; Say 'settings'
bcdboot V:\Windows /s V: /f BIOS; bcdedit /store V:\Boot\BCD /set '{default}' recoveryenabled no; bcdedit /store V:\Boot\BCD /set '{default}' bootstatuspolicy ignoreallfailures; bcdedit /store V:\Boot\BCD /set '{bootmgr}' timeout 0
bcdedit /store V:\Boot\BCD /enum '{default}'
Get-PSDrive V | Format-Table Used, Free
Set-Content -Encoding ascii dp2.txt "select vdisk file=`"$v`"`ndetach vdisk"; diskpart /s dp2.txt | Select-Object -Last 2; cmd /c rmdir C:\shadow; Say 'done'
Set-Content -Encoding ascii vhd.txt $v

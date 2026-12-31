# look.ps1 : how large is the Windows of this machine, and does it have what a PC needs?
$ErrorActionPreference = 'Continue'
(Get-ItemProperty 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion') | Select-Object ProductName, CurrentBuild, UBR, InstallationType, EditionID | Format-List
Get-PSDrive -PSProvider FileSystem | Format-Table Name, Used, Free
Get-Partition | Format-Table DiskNumber, PartitionNumber, Type, DriveLetter, Size
function Size($p) { $s = 0; $n = 0; foreach ($f in (Get-ChildItem $p -Recurse -Force -File -ErrorAction SilentlyContinue)) { $s += $f.Length; $n++ }; '{0,-60} {1,8:N0} MB {2,8} files' -f $p, ($s / 1MB), $n }
foreach ($d in 'C:\Windows\System32\DriverStore', 'C:\Windows\System32', 'C:\Windows\SysWOW64', 'C:\Windows\WinSxS\Manifests', 'C:\Windows\Installer', 'C:\Windows\assembly', 'C:\Windows\Microsoft.NET', 'C:\Windows\SystemApps', 'C:\Windows\Fonts', 'C:\Windows\servicing', 'C:\Windows\SoftwareDistribution', 'C:\Windows\Temp', 'C:\Users\Default', 'C:\ProgramData\Microsoft', 'C:\Program Files\Common Files', 'C:\Program Files\WindowsApps') { Size $d }
Get-ChildItem C:\Windows -Directory -Force | Select-Object -ExpandProperty Name | Out-String -Width 200
Get-ChildItem C:\Windows\System32\config -File -Force | Where-Object Length -gt 1MB | Format-Table Name, Length
foreach ($f in 'hdaudbus.sys', 'hdaudio.sys', 'intelide.sys', 'atapi.sys', 'ataport.sys', 'pciide.sys', 'e1g6032e.sys', 'E1G6032E.sys', 'i8042prt.sys', 'intelppm.sys', 'BasicDisplay.sys', 'vmbus.sys') { '{0} {1}' -f $f, (Test-Path "C:\Windows\System32\drivers\$f") }
foreach ($f in 'mshdc.inf', 'hdaudbus.inf', 'hdaudio.inf', 'nete1g3e.inf', 'keyboard.inf', 'msmouse.inf', 'cpu.inf', 'machine.inf') { '{0} {1}' -f $f, ((Get-ChildItem C:\Windows\INF\$f, "C:\Windows\System32\DriverStore\FileRepository\$f*" -ErrorAction SilentlyContinue | ForEach-Object FullName) -join '; ') }
foreach ($s in 'intelide', 'atapi', 'pciide', 'storahci', 'i8042prt', 'msahci') { $k = "HKLM:\SYSTEM\CurrentControlSet\Services\$s"; '{0}: Start {1} {2}' -f $s, (Get-ItemProperty $k -ErrorAction SilentlyContinue).Start, ((Get-ChildItem $k -ErrorAction SilentlyContinue | ForEach-Object { $_.PSChildName + '=' + (($_.GetValueNames() | ForEach-Object { "$_" }) -join ',') }) -join ' ') }
$t = Get-Date; vssadmin create shadow /for=C: 2>&1 | Out-Host
$r = (Get-WmiObject -List Win32_ShadowCopy).Create('C:\', 'ClientAccessible'); "WMI shadow: $($r.ReturnValue) $($r.ShadowID)"
Get-WmiObject Win32_ShadowCopy | Format-List ID, DeviceObject; "{0:N0} s" -f ((Get-Date) - $t).TotalSeconds
"processors: $((Get-WmiObject Win32_ComputerSystem).NumberOfLogicalProcessors), memory: $([int]((Get-WmiObject Win32_ComputerSystem).TotalPhysicalMemory / 1MB)) MB"

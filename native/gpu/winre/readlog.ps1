# What stress.exe has written on the disk of the small Windows
fsutil sparse setflag "$PWD\run.vhd" 0 | Out-Null
"select vdisk file=`"$PWD\run.vhd`"`nattach vdisk" | Set-Content -Encoding ascii dp3.txt; diskpart /s dp3.txt | Out-Null; Start-Sleep 4
$v = Get-Volume | Where-Object FileSystemLabel -eq 'WINRE' | Select-Object -First 1
if ($v -and -not $v.DriveLetter) { $v | Get-Partition | Add-PartitionAccessPath -AssignDriveLetter; Start-Sleep 2; $v = Get-Volume | Where-Object FileSystemLabel -eq 'WINRE' | Select-Object -First 1 }
if ($v) { Get-Content "$($v.DriveLetter):\work\log.txt", "$($v.DriveLetter):\work\net.txt" -ErrorAction SilentlyContinue } else { 'the disk cannot be read' }
"select vdisk file=`"$PWD\run.vhd`"`ndetach vdisk" | Set-Content -Encoding ascii dp4.txt; diskpart /s dp4.txt | Out-Null

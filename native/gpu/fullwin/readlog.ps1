# readlog.ps1 : what the copy of Windows has written on its disk
$v = (Get-Content vhd.txt).Trim(); Set-Content -Encoding ascii r1.txt "select vdisk file=`"$v`"`nattach vdisk readonly"; diskpart /s r1.txt | Out-Null; Start-Sleep 4
$p = Get-Partition | Where-Object { $_.DiskNumber -eq (Get-DiskImage $v).Number }; $l = ($p | Get-Volume | Where-Object DriveLetter).DriveLetter
if (-not $l) { 'the disk cannot be read' } else {
  "--- log.txt"; Get-Content "${l}:\work\log.txt" -Tail 45 -ErrorAction SilentlyContinue; "--- log2.txt"; Get-Content "${l}:\work\log2.txt" -Tail 12 -ErrorAction SilentlyContinue
  "--- devices"; Select-String -Path "${l}:\work\devices.txt" -Pattern 'Device Description|Driver Name|Status' -ErrorAction SilentlyContinue | ForEach-Object Line | Select-Object -First 90
  Get-ChildItem "${l}:\Windows\Minidump", "${l}:\Windows\MEMORY.DMP", "${l}:\Windows\LiveKernelReports" -Recurse -ErrorAction SilentlyContinue | Format-Table FullName, Length, LastWriteTime
  Get-WinEvent -Path "${l}:\Windows\System32\winevt\Logs\System.evtx" -MaxEvents 1500 -ErrorAction SilentlyContinue | Where-Object { $_.Level -le 2 -and $_.TimeCreated -gt (Get-Date).AddHours(-30) } | Select-Object -First 25 | ForEach-Object { '{0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, (($_.Message -split "`n")[0]) }
}
Set-Content -Encoding ascii r2.txt "select vdisk file=`"$v`"`ndetach vdisk"; diskpart /s r2.txt | Out-Null

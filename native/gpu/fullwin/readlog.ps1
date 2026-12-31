# readlog.ps1 : what the copy of Windows has written on its disk
$v = (Get-Content vhd.txt).Trim(); Set-Content -Encoding ascii r1.txt "select vdisk file=`"$v`"`nattach vdisk`nonline disk noerr`nattributes disk clear readonly noerr`nselect partition 1`nassign letter=V noerr"; $o = diskpart /s r1.txt; Start-Sleep 3
if (-not (Test-Path V:\work)) { 'the disk cannot be read'; $o | Select-Object -Last 12 } else {
  "--- log.txt"; Get-Content V:\work\log.txt -Tail 60 -ErrorAction SilentlyContinue; "--- log2.txt"; Get-Content V:\work\log2.txt -Tail 14 -ErrorAction SilentlyContinue; "--- session 0"; Get-Content V:\work\s0\log.txt -Tail 6 -ErrorAction SilentlyContinue
  "--- devices"; Select-String -Path V:\work\devices.txt -Pattern 'Device Description|Driver Name|Status' -ErrorAction SilentlyContinue | ForEach-Object Line | Select-Object -First 100
  Get-ChildItem V:\Windows\Minidump, V:\Windows\MEMORY.DMP, V:\Windows\LiveKernelReports -Recurse -ErrorAction SilentlyContinue | Format-Table FullName, Length, LastWriteTime
  Get-WinEvent -Path V:\Windows\System32\winevt\Logs\System.evtx -MaxEvents 1500 -ErrorAction SilentlyContinue | Where-Object { $_.Level -le 2 -and $_.TimeCreated -gt (Get-Date).AddHours(-30) } | Select-Object -First 25 | ForEach-Object { '{0:HH:mm:ss} {1} {2}: {3}' -f $_.TimeCreated, $_.ProviderName, $_.Id, (($_.Message -split "`n")[0]) }
}
Set-Content -Encoding ascii r2.txt "select vdisk file=`"$v`"`ndetach vdisk"; diskpart /s r2.txt | Out-Null

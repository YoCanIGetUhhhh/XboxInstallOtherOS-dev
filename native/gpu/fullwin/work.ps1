# work.ps1 : what a desktop does, again and again: programs, sound, network, disk, settings
$ErrorActionPreference = 'SilentlyContinue'; Set-Location C:\work; $n = 0
function Say($s) { Add-Content log2.txt ('{0:HH:mm:ss} {1}' -f (Get-Date), $s) }
Say 'start'
while ($true) {
  $n++; $t = Get-Date
  foreach ($p in 'notepad', 'mspaint', 'winver', 'regedit', 'taskmgr', 'write', 'control', 'explorer') { try { $x = Start-Process $p -PassThru; Start-Sleep 4; if ($x -and $p -ne 'explorer') { Stop-Process $x -Force } } catch { Say "$p`: $_" } }
  $w = New-Object Media.SoundPlayer 'C:\Windows\Media\chimes.wav'; for ($i = 0; $i -lt 6; $i++) { $w.PlaySync() }
  $s = 0; for ($i = 0; $i -lt 200000; $i++) { $s = ($s * 31 + $i) % 1000003 }
  Get-ChildItem C:\Windows\System32 -Filter *.dll | Get-FileHash -Algorithm SHA256 | Measure-Object | Out-Null
  Compress-Archive C:\Windows\INF\*.inf C:\work\inf.zip -Force; Expand-Archive C:\work\inf.zip C:\work\inf -Force; Remove-Item C:\work\inf -Recurse -Force
  Get-NetAdapter | Out-String | Add-Content net.txt; Test-Connection 10.0.2.2 -Count 3 | Out-Null
  Get-WinEvent -LogName System -MaxEvents 200 | Out-Null; Get-CimInstance Win32_PnPEntity | Out-Null
  Say ('round {0}: {1:N0} s, {2}' -f $n, ((Get-Date) - $t).TotalSeconds, $s)
}

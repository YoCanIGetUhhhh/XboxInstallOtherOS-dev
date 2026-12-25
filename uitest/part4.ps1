# disks and ISO files on the Dev storage, the chart
$dd = 'D:\DevelopmentFiles\InstallOtherOS'
function DFiles { Say ("dev files: " + ((Get-ChildItem $dd -File -ErrorAction SilentlyContinue | Sort-Object Name | ForEach-Object { "$($_.Name) $($_.Length)" }) -join ', ')) }
function Small { $script:hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1 }
function Slice($n) { $w = Win; ($w.FindAll($S::Descendants, $true_) | Where-Object { $_.Current.ClassName -eq 'Button' } | Select-Object -Last 1).Current.Name }
function Move($x, $y) { for ($k = 4; $k -ge 0; $k--) { [Win]::SetCursorPos($x - $k, $y) | Out-Null; [Win]::mouse_event(1, 1, 0, 0, [UIntPtr]::Zero); [Win]::mouse_event(1, -1, 0, 0, [UIntPtr]::Zero); Start-Sleep -Milliseconds 120 }; Start-Sleep 1 }
fsutil file createnew "$ls\shared\x.bin" 3000000000 | Out-Null; Get-ChildItem "$ls\VM2.img" | ForEach-Object { $z = [IO.File]::Open($_.FullName, 'Open', 'ReadWrite'); $z.Position = 1GB; $bb = New-Object byte[] (64MB); for ($k = 0; $k -lt 120; $k++) { $z.Write($bb, 0, $bb.Length) }; $z.Close() }
Small; Press 'Settings'; Press 'Back'; Start-Sleep 2; Shot 'main'; Say (Names)
$c = Find 'All storage*'
if ($c) {
  $r = $c.Current.BoundingRectangle; Say "chart $r"
  foreach ($q in @(@(66, 30, 'h1'), @(40, 30, 'h2'), @(54, 80, 'h3'))) { Move ([int]($r.X + $q[0])) ([int]($r.Y + $q[1])); Shot $q[2]; Say "at $($q[2]): $($c.Current.Name)" }
  Move 600 520; Say "outside: $($c.Current.Name)"; Shot 'out'
  (Find 'Settings').SetFocus(); Start-Sleep 1; [System.Windows.Forms.SendKeys]::SendWait('{DOWN}'); Start-Sleep 1; Shot 'focus'
  for ($i = 0; $i -lt 8; $i++) { [System.Windows.Forms.SendKeys]::SendWait('{RIGHT}'); Start-Sleep -Milliseconds 700; Shot "k$i" }
  Shot 'keys'
} else { Say 'NO CHART' }
Press 'Machine: *'; Shot 'list'
Press '+ New machine*'; Shot 'new'; Say (Names)
Press 'Move this ISO*'; for ($i = 0; $i -lt 60; $i++) { Start-Sleep 2; if (-not (Find 'Move this ISO*')) { break } }; Shot 'moved'; Files; DFiles
for ($i = 0; $i -lt 9; $i++) { Press 'Smaller disk' }; Shot 'small'
Press 'Create and start*'; Start-Sleep 1; Shot 'toosmall'; Press 'Cancel'
for ($i = 0; $i -lt 6; $i++) { Press 'Bigger disk' }; Press 'Dev storage*'; Shot 'area1'; Press 'App storage*'; Shot 'area2'
Press 'Create and start*'; Start-Sleep 5; Shot 'starting'
if (Find 'Create it anyway') { Press 'Create it anyway' }
for ($i = 1; $i -le 5; $i++) { Start-Sleep 12; Shot "run$i" }
Files; DFiles
[Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); Start-Sleep 1
[Win]::Hot(0x51); Start-Sleep 25; [Win]::Hot(0x51); Start-Sleep 25; Small; Shot 'stopped'; Say (Names)
Press 'Machine: *'; Shot 'list2'; Press 'Debian*'; Shot 'debian'; Press 'Linux Mint*'; Shot 'mint'
Press 'Back'; Press 'Show storage folder'; Shot 'files'; Files; DFiles
Get-ChildItem $ls -File -Filter '*.log' | ForEach-Object { Say $_.Name; Get-Content $_.FullName -Tail 70 | ForEach-Object { Write-Host "XFF   $_" } }
# a new installation of the app: the machine on the Dev storage must still be there
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3
Get-ChildItem $ls -File | Remove-Item -Force -ErrorAction SilentlyContinue
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 12; Small; Shot 'again'; Files; Press 'Machine: *'; Shot 'list3'; Say (Names)
Press 'Delete'; Start-Sleep 1; Press 'Delete Linux Mint'; Start-Sleep 1; Shot 'deleted'; DFiles
# without the Dev storage everything stays as it was
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3; Remove-Item 'D:\DevelopmentFiles' -Recurse -Force
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 10; Small; Press 'Machine: *'; Press '+ New machine*'; Press 'App storage*'; Shot 'nodev'
Press 'Create and start*'; Start-Sleep 1; Shot 'nodev2'; Files

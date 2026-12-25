# the same tools as in ui.ps1 are there already
$hw = [IntPtr](Win).Current.NativeWindowHandle
[Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; Start-Sleep 1
Shot 'main'; Press 'Machine: *'; Shot 'list'
Press 'MiniOS, *'; Shot 'chosen'; Files
Press '+ New machine*'; Shot 'new'; Press '25 GB*'; Shot 'size'
if ($env:ISO) {
  Press 'Create and start the installer'; Start-Sleep 5; Shot 'starting'
  if (Find 'Create it anyway') { Press 'Create it anyway' }
  for ($i = 1; $i -le 7; $i++) { Start-Sleep 28; Shot "run$i" }
  Files
  [Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); Start-Sleep 1
  [Win]::Hot(0x51); Start-Sleep 6; Shot 'stop1'; Start-Sleep 25; Shot 'stop2'; [Win]::Hot(0x51); Start-Sleep 25; Shot 'stop3'; Say (Names)
  $hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null
  Press 'Machine: *'; Shot 'list2'; Files; Get-ChildItem $ls -File -Filter '*.txt' | ForEach-Object { Say $_.Name; Get-Content $_.FullName -Tail 40 | ForEach-Object { Write-Host "XFF   $_" } }
}

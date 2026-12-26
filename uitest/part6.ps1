# a disk with nothing on it; then: installed system on the disk, started from the ISO file, ISO taken out with Ctrl + Alt + Shift + E
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1; Shot 'main'
Press 'Start Debian'; Start-Sleep 1; Shot 'nothing'; Press 'Cancel'; Start-Sleep 1
Press 'Machine: *'; Shot 'list'; Press 'Linux Mint*'; Press 'Boot from ISO'; Start-Sleep 1; Press 'linuxmint*'; Shot 'which'; Press 'Boot'; Start-Sleep 100; Shot 'iso'
[Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); Start-Sleep 1
[Win]::Hot(0x45); Start-Sleep 5; Shot 'ask'; [Win]::Hot(0x45); Start-Sleep 2; Shot 'eject1'
for ($i = 1; $i -le 8; $i++) { Start-Sleep 12; Shot "after$i" }
[Win]::Hot(0x51); Start-Sleep 20; [Win]::Hot(0x51); Start-Sleep 25; $hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null
Press 'Start Linux Mint*'; Start-Sleep 45; Shot 'disk1'; Start-Sleep 25; Shot 'disk2'
Get-Content "$ls\checks.log" -ErrorAction SilentlyContinue | Select-String 'ISO|eject|system_reset|Stop|Storage' | ForEach-Object { Write-Host "XFF   $_" }

# take the ISO file out and restart: Ctrl + Alt + Shift + E
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1; Shot 'main'
Press 'Machine: *'; Press '+ New machine*'; Press 'Create and start*'; Start-Sleep 5; if (Find 'Create it anyway') { Press 'Create it anyway' }
Start-Sleep 75; Shot 'iso'
[Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); Start-Sleep 1
[Win]::Hot(0x45); Start-Sleep 1; Shot 'ask'; Start-Sleep 1; [Win]::Hot(0x45); Start-Sleep 2; Shot 'eject1'; Start-Sleep 6; Shot 'eject2'; Start-Sleep 12; Shot 'eject3'
[Win]::Hot(0x51); Start-Sleep 12; [Win]::Hot(0x51); Start-Sleep 25; Shot 'end'
Get-Content "$ls\checks.log" -ErrorAction SilentlyContinue | Select-String 'ISO|eject|sysrq|system_reset|Stop' | ForEach-Object { Write-Host "XFF   $_" }

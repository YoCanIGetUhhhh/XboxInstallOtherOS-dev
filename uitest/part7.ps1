# the memory safety valve: the switch in Settings, and an installed Mint with it (needs the installed Mint, PART=6 files)
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1; Shot 'main'
function Flag { Say ("memvalve.off is there: " + (Test-Path "$ls\memvalve.off")) }
Press 'Settings'; Start-Sleep 1; Flag; Press 'Memory safety valve: ON*'; Start-Sleep 1; Shot 'off'; Flag; $b = Find 'Memory safety valve*'; if ($b) { Say $b.Current.Name }
Press 'Memory safety valve: off*'; Start-Sleep 1; Shot 'on'; Flag; $b = Find 'Memory safety valve*'; if ($b) { Say $b.Current.Name }
Press 'Memory safety valve: ON*'; Press 'Reset to defaults'; Start-Sleep 1; Flag
Press 'Back'; Press 'Machine: *'; Press '*, 40 GB*'; Shot 'list'; if (Find 'Back') { Press 'Back' }; Start-Sleep 1; Shot 'chosen'
Press 'Start *'; Start-Sleep 60; Shot 'mint1'; Start-Sleep 40; Shot 'mint2'
[Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Hot(0x51); Start-Sleep 25; [Win]::Hot(0x51); Start-Sleep 25; Shot 'end'
foreach ($f in 'checks.log', 'qemu-out.txt') { if (Test-Path "$ls\$f") { Say $f; Get-Content "$ls\$f" | Select-String 'valve|balloon|^memory|main loop|Memory|Switches|Engine|error|closed' | Select-Object -First 40 | ForEach-Object { Write-Host "XFF   $_" } } }

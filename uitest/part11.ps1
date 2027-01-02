# a new machine with an ISO file of Windows: here only a file with what the start of such a CD says. It gets an IDE disk, an Intel network card and a clock with the local time.
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; Start-Sleep 1
function Lines($f) { $h = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $h; $t = $r.ReadToEnd(); $r.Close(); $t -split "`n" }
Press 'Machine: *'; Press '+ New machine*'; Start-Sleep 1; for ($i = 0; $i -lt 3 -and -not (Find 'Win10*'); $i++) { Press 'minios*' }; Shot 'win1'; Say (Names)
Press 'Create and start the installer'; Start-Sleep 5; if (Find 'Create it anyway') { Press 'Create it anyway' }
Start-Sleep 25; Shot 'win2'; Files; Get-ChildItem $ls -Filter '*.cfg' | ForEach-Object { Say ("$($_.Name): " + ((Get-Content $_.FullName) -join ' / ')) }
foreach ($f in Get-ChildItem $ls -File | Where-Object { $_.Extension -in '.txt', '.log' }) { Say $f.Name; Lines $f.FullName | Select-String 'Windows|if=ide|e1000|virtio-net|localtime|rror|BOOT |no driver|extra room' | Select-Object -First 25 | ForEach-Object { $l = "$_".TrimEnd(); Write-Host ("XFF   " + $l.Substring(0, [Math]::Min(1500, $l.Length))) } }
# the same machine again after the app was closed: the settings show the disk type
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 14; Shot 'mainwin'
# the picture on the main screen belongs to the chosen machine: the penguin for Linux, the other one for Windows
Press 'Machine: *'; Start-Sleep 1; Say (Names); Press 'Debian*'; Start-Sleep 1; if (Find 'Back') { Press 'Back' }; Start-Sleep 1; Shot 'maintux'
Press 'Machine: *'; Press 'Windows*'; Start-Sleep 1; if (Find 'Back') { Press 'Back' }; Start-Sleep 1; Shot 'mainwin2'
Press 'Settings*'; Start-Sleep 1; Say ("disk: " + (Find 'Disk type*').Current.Name); Shot 'win3'; Press 'Back'
# an ISO file of another system on the same empty disk: the faster devices again
Press 'Machine: *'; Press 'Boot from ISO'; Start-Sleep 1; Press 'minios*'; Shot 'win4'; Press 'Boot'; Start-Sleep 20; Shot 'win5'; Get-ChildItem $ls -Filter 'windows*.cfg' | ForEach-Object { Say $_.Name }
foreach ($f in Get-ChildItem $ls -File -Filter '*.log') { Say $f.Name; Lines $f.FullName | Select-String 'Windows, |Command: |BOOT ' | Select-Object -Last 3 | ForEach-Object { $l = "$_".TrimEnd(); Write-Host ("XFF   " + $l.Substring(0, [Math]::Min(1500, $l.Length))) } }

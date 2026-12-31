# a new machine with an ISO file of Windows: here only a file with what the start of such a CD says. It gets an IDE disk, an Intel network card and a clock with the local time.
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; Start-Sleep 1
function Lines($f) { $h = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $h; $t = $r.ReadToEnd(); $r.Close(); $t -split "`n" }
Press 'Machine: *'; Press '+ New machine*'; Start-Sleep 1; Press 'Win10*'; Shot 'win1'; Say (Names)
Press 'Create and start the installer'; Start-Sleep 5; if (Find 'Create it anyway') { Press 'Create it anyway' }
Start-Sleep 25; Shot 'win2'; Files; Get-ChildItem $ls -Filter '*.cfg' | ForEach-Object { Say ("$($_.Name): " + ((Get-Content $_.FullName) -join ' / ')) }
foreach ($f in Get-ChildItem $ls -File | Where-Object { $_.Extension -in '.txt', '.log' }) { Say $f.Name; Lines $f.FullName | Select-String 'Windows|if=ide|e1000|virtio-net|localtime|rror|BOOT |no driver|extra room' | Select-Object -First 25 | ForEach-Object { $l = "$_".TrimEnd(); Write-Host ("XFF   " + $l.Substring(0, [Math]::Min(700, $l.Length))) } }
# the same machine again after the app was closed: the settings show the disk type
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 14; Press 'Settings*'; Start-Sleep 1; Say ("disk: " + (Find 'Disk type*').Current.Name); Shot 'win3'; Press 'Back'
# an ISO file of another system on the same empty disk: the faster devices again
Press 'Machine: *'; Press 'Boot from ISO'; Start-Sleep 1; Shot 'win4'; Say (Names)

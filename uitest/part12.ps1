# a machine for Windows whose screen is black while it writes to the disk (a tiny program in place of Windows): the message on the black screen; and saved code of its own for each machine
$boot = [Convert]::FromBase64String('+jHAjtiOwI7QvAB8+4gWIH2+p3y5CQDoLQC5DADoYAC5BgDoIQC4EwDNELkmAOg0ALkFAOgQALkJAOhDALoEBrgAIO/06/1RuAMAzRC9DAC+p3yshMB0CbQOuwcAzRDr8k117FnoCgD0ix5sBCn7ePfDici6EgD34gMGbASJx8NRuBMAzRBZ6Oj/vhB9ihYgfbgAQ1fNE19mgwYYfUCLHmwEKft45MNUaGlzIGlzIGEgc21hbGwgcHJvZ3JhbSB0aGF0IG9ubHkgdGVzdHMgdGhlIG1lc3NhZ2Ugb24gYSBibGFjayBzY3JlZW4uIA0KAEVycm9yIGxvYWRpbmcgb3BlcmF0aW5nIHN5c3RlbQAQAEAAAAAAEAAIAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAVao=')
function VmText { $w = Win; if (-not $w) { return '' }; $c = New-Object System.Windows.Automation.PropertyCondition($A::AutomationIdProperty, 'VmStatus'); $e = $w.FindFirst($S::Descendants, $c); if ($e) { $e.Current.Name } else { '' } }
function Lines($f) { $h = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $h; $t = $r.ReadToEnd(); $r.Close(); $t -split "`n" }
function Store { foreach ($f in Get-ChildItem $ls -File | Where-Object { $_.Extension -in '.txt', '.log' }) { Lines $f.FullName | Select-String 'translations:|Faster starts|info blockstats' | Select-Object -Last 4 | ForEach-Object { $l = "$_".TrimEnd(); Say ("$($f.Name): " + $l.Substring(0, [Math]::Min(200, $l.Length))) } } }
function Follow($secs) {
  $last = '?'; $t0 = Get-Date
  while (((Get-Date) - $t0).TotalSeconds -lt $secs) {
    $t = (VmText) -replace "`r?`n", ' / '; $k = $t -replace '\d+ MB', 'N MB'
    if ($t -ne $last) { Say ("text: " + $t); $last = $t }
    if ($t -and -not $shots[$k]) { $shots[$k] = 1; Shot ("t" + $shots.Count) }
    if (Find 'Start *') { Say 'back on the main screen'; return }
    Start-Sleep -Milliseconds 700
  }
}
$shots = @{}
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3
foreach ($d in 'VM2.img', 'vmdisk.img') { $h = [IO.File]::Open("$ls\$d", 'Open', 'ReadWrite'); $h.Write($boot, 0, $boot.Length); $h.Close() }
[IO.File]::WriteAllText("$ls\windows-2.cfg", '1'); [IO.File]::WriteAllText("$ls\slot.cfg", '2')
Remove-Item "$ls\codestore-own.cfg" -ErrorAction SilentlyContinue; [IO.File]::WriteAllBytes("$ls\codestore.bin", (New-Object byte[] 1MB))
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 12; Files; Press 'Start *'; Follow 170
Start-Sleep 12; Files; Store
# the same machine again: it uses what was saved for it; then the keys for stopping while the screen is black
Press 'Start *'; Follow 15; [System.Windows.Forms.SendKeys]::SendWait('^%+q'); Say 'keys'; Follow 9; [System.Windows.Forms.SendKeys]::SendWait('^%+q'); Say 'keys again'; Follow 20
Start-Sleep 12; Store
# the other machine gets a file of its own
Press 'Machine: *'; Press 'Debian*'; Start-Sleep 1; if (Find 'Back') { Press 'Back' }; Press 'Start *'; Follow 18; [System.Windows.Forms.SendKeys]::SendWait('^%+q'); Say 'keys'; Follow 3; [System.Windows.Forms.SendKeys]::SendWait('^%+q'); Say 'keys again'; Follow 20; Start-Sleep 12; Files
# one export has the last run of each machine
Press 'Export log'; Start-Sleep 3; $x = Get-ChildItem "$ls\log-exports" | Sort-Object LastWriteTime | Select-Object -Last 1; Say "export: $($x.Name) $($x.Length)"; Lines $x.FullName | Select-String '^=== |^--- |^time, minute|^translations' | ForEach-Object { Say ("export: " + "$_".TrimEnd().Substring(0, [Math]::Min(150, "$_".TrimEnd().Length))) }

# Which functions of Windows are at these places?  With Microsoft's own symbols; the file and the build are those of this test machine.
$c = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\Debuggers\x64\cdb.exe' -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $c) { 'no debugger here'; exit 1 }
$env:_NT_SYMBOL_PATH = "srv*$env:TEMP\sym*https://msdl.microsoft.com/download/symbols"
foreach ($l in Get-Content "$PSScriptRoot\names.txt") {
  $w = $l.Trim() -split '\s+'; if ($w.Count -lt 2) { continue }
  $f = "C:\Windows\System32\$($w[0])"; if ($w[0] -like '*.sys' -and -not (Test-Path $f)) { $f = "C:\Windows\System32\drivers\$($w[0])" }
  "=== $f $((Get-Item $f).VersionInfo.ProductVersion)"
  # the name that the debugger gives the file, whatever it is
  $n = & $c.FullName -z $f -c "lm 1m; q" 2>&1 | ForEach-Object { "$_".Trim() } | Where-Object { $_ -match '^(0:\d+> )?(\w+)$' -and $_ -notmatch 'quit' } | ForEach-Object { ($_ -replace '^0:\d+> ', '') } | Select-Object -First 1
  $m = $n; "module: $m"
  $cmd = ".reload /f; lm; " + (($w | Select-Object -Skip 1 | ForEach-Object { if ($_ -like 'u*') { $a = $_.Substring(1); ".echo @@ $a; u $m+0x$a L40" } else { ".echo @@ $_; ln $m+0x$_" } }) -join '; ') + '; q'
  & $c.FullName -z $f -c $cmd 2>&1 | Where-Object { $_ -match '\S' } | Select-Object -Skip 12 | ForEach-Object { "$_" }
}

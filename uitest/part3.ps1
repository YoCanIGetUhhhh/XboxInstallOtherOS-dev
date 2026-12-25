# Settings > Storage test
Press 'Settings'; Start-Sleep 1; Press 'Storage test'; Start-Sleep 45; Shot 'storagetest'; Files
Get-ChildItem "$ls\storagetest*" -ErrorAction SilentlyContinue | ForEach-Object { Say "LEFT OVER $($_.FullName)" }
Get-ChildItem $ls -File -Filter '*.txt' | ForEach-Object { Say $_.Name; Get-Content $_.FullName -Tail 25 | ForEach-Object { Write-Host "XFF   $_" } }

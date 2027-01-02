# Uses the app like a person: looks for buttons by their name, presses them, takes pictures. Pictures go to the log as text (XFFSHOT).
Add-Type -AssemblyName System.Drawing, System.Windows.Forms, UIAutomationClient, UIAutomationTypes, WindowsBase
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class Win {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern bool MoveWindow(IntPtr h, int x, int y, int w, int t, bool r);
  [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
  [DllImport("user32.dll")] public static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint f, UIntPtr e);
  static void K(byte vk, byte sc, bool up) { keybd_event(vk, sc, up ? 2u : 0u, UIntPtr.Zero); System.Threading.Thread.Sleep(60); }
  public static void Hot(byte vk) { K(0x11, 0x1D, false); K(0x12, 0x38, false); K(0x10, 0x2A, false); K(vk, 0x10, false); K(vk, 0x10, true); K(0x10, 0x2A, true); K(0x12, 0x38, true); K(0x11, 0x1D, true); }
  public static void Click(int x, int y) { SetCursorPos(x, y); System.Threading.Thread.Sleep(80); mouse_event(2, 0, 0, 0, UIntPtr.Zero); System.Threading.Thread.Sleep(60); mouse_event(4, 0, 0, 0, UIntPtr.Zero); }
}
"@
$fam = (Get-AppxPackage *XboxVmHost*).PackageFamilyName
$ls = "$env:LOCALAPPDATA\Packages\$fam\LocalState"
$t0 = Get-Date
function Say($s) { Write-Host ("XFF {0,6:N1} {1}" -f ((Get-Date) - $t0).TotalSeconds, $s) }
function Shot($name) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $m = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($m)
  try { $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size) } catch { Say "no picture: $_"; return }
  $s = New-Object IO.MemoryStream; $enc = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
  $p = New-Object System.Drawing.Imaging.EncoderParameters 1; $p.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), 70L
  $m.Save($s, $enc, $p); $d = [Convert]::ToBase64String($s.ToArray()); Write-Host "XFF 0 SHOT $name $($d.Length)"
  for ($i = 0; $i -lt $d.Length; $i += 200) { Write-Host ("XFFSHOT " + $d.Substring($i, [Math]::Min(200, $d.Length - $i))) }
  Write-Host "XFF 0 SHOTEND $name"
}
$A = [System.Windows.Automation.AutomationElement]; $S = [System.Windows.Automation.TreeScope]; $true_ = [System.Windows.Automation.Condition]::TrueCondition
function Win { $A::RootElement.FindAll($S::Children, $true_) | Where-Object { $_.Current.Name -like '*Install Other OS*' -or $_.Current.Name -like '*XboxVmHost*' } | Select-Object -First 1 }
function Names { $w = Win; if (-not $w) { return "no window" }; ($w.FindAll($S::Descendants, $true_) | Where-Object { $_.Current.Name -and -not $_.Current.IsOffscreen } | ForEach-Object { $_.Current.ControlType.ProgrammaticName.Replace('ControlType.', '') + ':' + $_.Current.Name + $(if (-not $_.Current.IsEnabled) { ' (off)' }) }) -join ' | ' }
function Find($like) { $w = Win; if (-not $w) { return $null }; $w.FindAll($S::Descendants, $true_) | Where-Object { $_.Current.Name -like $like -and $_.Current.ControlType -ne [System.Windows.Automation.ControlType]::Text } | Select-Object -First 1 }
function Press($like) {
  for ($i = 0; $i -lt 25; $i++) { $e = Find $like; if ($e) { break }; Start-Sleep -Milliseconds 200 }
  if (-not $e) { Say "NOT THERE: $like"; Say (Names); return }
  $n = $e.Current.Name
  try { $e.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern).Invoke() }
  catch { try { $e.GetCurrentPattern([System.Windows.Automation.SelectionItemPattern]::Pattern).Select() } catch { $r = $e.Current.BoundingRectangle; [Win]::Click([int]($r.X + $r.Width / 2), [int]($r.Y + $r.Height / 2)) } }
  Say "pressed: $n"; Start-Sleep -Milliseconds 900
}
function Sparse($name, $gb, $text, $at) {
  $f = "$ls\$name"; $s = [IO.File]::Create($f); $s.Close(); fsutil sparse setflag $f | Out-Null; $s = [IO.File]::Open($f, 'Open', 'ReadWrite'); $s.SetLength($gb * 1GB)
  if ($text) { $s.Position = $at; $b = [Text.Encoding]::ASCII.GetBytes($text); $s.Write($b, 0, $b.Length) }; $s.Close()
}
function Files { Say ("files: " + ((Get-ChildItem $ls -File | Sort-Object Name | ForEach-Object { "$($_.Name) $($_.Length)" }) -join ', ')); if (Test-Path "$ls\machines.cfg") { Say ("machines.cfg: " + ((Get-Content "$ls\machines.cfg") -join ' / ').Replace("`t", ';')) }; if (Test-Path "$ls\slot.cfg") { Say ("chosen: " + (Get-Content "$ls\slot.cfg")) } }
New-Item -ItemType Directory -Force $ls | Out-Null
# like on the Xbox before the list: Debian on VM1, MiniOS on VM2, its ISO file, own settings
Sparse 'vmdisk.img' 10 "PRETTY_NAME=`"Debian GNU/Linux 13 (trixie)`"`nNAME=`"Debian GNU/Linux`"`n" 3123456789
Sparse 'VM2.img' 20 "linux /minios/boot/vmlinuz" 777777777
Sparse 'minios-bookworm-flux-minimum-amd64-5.1.1.iso' 1 '' 0; (Get-Item "$ls\minios-bookworm-flux-minimum-amd64-5.1.1.iso").LastWriteTime = '2026-10-20'
if ($env:PART -eq '11') { Sparse 'Win10_22H2_English_x64v1.iso' 5 'MICROSOFT CORPORATION' 33086 }
if ($env:ISO) { curl.exe -sSL -o "$ls\linuxmint-27-xfce-64bit.iso" $env:ISO; Say "ISO: $((Get-Item "$ls\linuxmint-27-xfce-64bit.iso").Length)" }
foreach ($f in 'ram.cfg', 'ram-2.cfg') { [IO.File]::WriteAllText("$ls\$f", '3072') }; [IO.File]::WriteAllText("$ls\tb.cfg", '512'); [IO.File]::WriteAllText("$ls\net.on", '')
if ($env:PART -eq '4') { New-Item -ItemType Directory -Force 'D:\DevelopmentFiles' | Out-Null; icacls 'D:\DevelopmentFiles' /grant '*S-1-15-2-1:(OI)(CI)F' | Out-Null; $z = [IO.File]::Open("$ls\VM2.img", 'Open', 'ReadWrite'); $z.Position = 1GB; $bb = New-Object byte[] (64MB); $bb[5] = 7; for ($k = 0; $k -lt 160; $k++) { $z.Write($bb, 0, $bb.Length) }; $z.Close(); Say "VM2 filled" }
if ($env:PART -in '6', '7', '8', '9', '10') { python -m pip install -q zstandard; Remove-Item "$ls\VM2.img"; $q = (Get-ChildItem mint -Recurse -Filter '*.zst')[0].FullName; python "$PSScriptRoot\unpack.py" $q "$ls\VM2.img"; Remove-Item $q; Say "installed Mint: $((Get-Item "$ls\VM2.img").Length)" }
Say "start"; Start-Process "shell:AppsFolder\$fam!App"
for ($i = 0; $i -lt 60; $i++) { if (Win) { break }; Start-Sleep -Milliseconds 500 }
if (-not (Win)) { Say 'the app has no window'; Get-WinEvent -LogName 'Microsoft-Windows-TWinUI/Operational' -MaxEvents 12 -ErrorAction SilentlyContinue | ForEach-Object { Say $_.Message }; Get-WinEvent -LogName Application -MaxEvents 8 -ErrorAction SilentlyContinue | ForEach-Object { Say $_.Message.Substring(0, [Math]::Min(300, $_.Message.Length)) }; Shot 'nowindow'; exit 0 }
Start-Sleep 3; Say (Names); Shot 'main1'
Start-Sleep 22; Files; Shot 'main2'
if ($env:PART -eq '3') { New-Item -ItemType Directory -Force 'D:\DevelopmentFiles' | Out-Null; icacls 'D:\DevelopmentFiles' /grant '*S-1-15-2-1:(OI)(CI)F' | Out-Null; . "$PSScriptRoot\part3.ps1"; exit 0 }
if ($env:PART -eq '6') { . "$PSScriptRoot\part6.ps1"; exit 0 }
if ($env:PART -eq '7') { . "$PSScriptRoot\part7.ps1"; exit 0 }
if ($env:PART -eq '8') { . "$PSScriptRoot\part8.ps1"; exit 0 }
if ($env:PART -eq '9') { . "$PSScriptRoot\part9.ps1"; exit 0 }
if ($env:PART -eq '11') { . "$PSScriptRoot\part11.ps1"; exit 0 }
if ($env:PART -eq '12') { . "$PSScriptRoot\part12.ps1"; exit 0 }
if ($env:PART -eq '10') { . "$PSScriptRoot\part10.ps1"; exit 0 }
if ($env:PART -eq '5') { . "$PSScriptRoot\part5.ps1"; exit 0 }
if ($env:PART -eq '4') { . "$PSScriptRoot\part4.ps1"; exit 0 }
if ($env:PART -eq '2') { . "$PSScriptRoot\part2.ps1"; exit 0 }
Press 'Machine: *'; Say (Names); Shot 'list'
Press 'MiniOS*'; Shot 'chosen2'; Files
Press 'Rename'; Start-Sleep 1; Shot 'rename'; [System.Windows.Forms.SendKeys]::SendWait('^a'); [System.Windows.Forms.SendKeys]::SendWait('Mini Test'); Start-Sleep 1; Press 'Save'; Shot 'renamed'; Files
Press '+ New machine*'; Shot 'new1'; Say (Names)
Press '25 GB*'; Press '30 GB*'; Press 'minios*'; Shot 'new2'; Press 'none*'; Shot 'new3'
Press 'Back'; Shot 'back'
Press 'Boot from ISO'; Start-Sleep 1; Shot 'iso'; Say (Names); Press 'Cancel'
Press 'Delete'; Start-Sleep 1; Shot 'delete'; Press 'Delete Mini Test'; Start-Sleep 1; Shot 'deleted'; Files
Press 'Back'; Shot 'main3'; Say (Names)
Press 'Settings'; Start-Sleep 1; Shot 'settings'; Press 'Back'
Press 'Show storage folder'; Shot 'storage'
Files

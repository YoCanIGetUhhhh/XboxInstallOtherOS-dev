# Windows programs with Direct3D 9 in the installed Mint: drawn straight, in the app itself; the switch in Settings
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Threading;
public static class In {
  [DllImport("user32.dll")] static extern short VkKeyScanW(char c);
  [DllImport("user32.dll")] static extern uint MapVirtualKeyW(uint c, uint t);
  [DllImport("user32.dll")] static extern void keybd_event(byte vk, byte scan, uint f, UIntPtr e);
  [DllImport("user32.dll")] static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
  [DllImport("user32.dll")] static extern bool GetCursorPos(out P p);
  [DllImport("user32.dll")] static extern bool GetCursorInfo(ref CI c);
  struct P { public int x, y; }  struct CI { public int size, flags; public IntPtr cur; public P p; }
  static void K(byte vk, bool up) { keybd_event(vk, (byte)MapVirtualKeyW(vk, 0), up ? 2u : 0u, UIntPtr.Zero); Thread.Sleep(35); }
  public static void Text(string s) { foreach (char c in s) { short v = VkKeyScanW(c); if (v == -1) continue; bool sh = (v & 0x100) != 0; if (sh) K(0x10, false); K((byte)v, false); K((byte)v, true); if (sh) K(0x10, true); } }
  public static void Enter() { K(0x0D, false); K(0x0D, true); }
  public static void Key(byte vk) { K(vk, false); K(vk, true); }
  public static void Chord(byte a, byte b, byte c) { K(a, false); K(b, false); K(c, false); K(c, true); K(b, true); K(a, true); }
  public static void Move(int dx, int dy, int n) { for (int i = 0; i < n; i++) { mouse_event(1, dx, dy, 0, UIntPtr.Zero); Thread.Sleep(16); } }
  public static void Button(bool down) { mouse_event(down ? 2u : 4u, 0, 0, 0, UIntPtr.Zero); Thread.Sleep(60); }
  public static string Arrow() { P p; GetCursorPos(out p); CI c = new CI(); c.size = Marshal.SizeOf(typeof(CI)); GetCursorInfo(ref c); return p.x + "," + p.y + ((c.flags & 1) == 0 || c.cur == IntPtr.Zero ? " hidden" : " to be seen"); }
}
"@
function SwapFile($when) { Say ("second disk, " + $when + ": " + ((Get-ChildItem $ls -Recurse -Filter '*.swap' -ErrorAction SilentlyContinue | ForEach-Object { "$($_.Name) $($_.Length), takes " + ((fsutil file queryallocranges offset=0 length=$($_.Length) $_.FullName | Measure-Object).Count) + " pieces" }) -join ', ')) }
function LogTail($re, $n) { Get-Content "$ls\checks.log" | Select-String $re | Select-Object -Last $n | ForEach-Object { Write-Host "XFF   $_" } }
CheckNetIsolation LoopbackExempt -a "-n=$fam" | Out-Null
New-Item -ItemType Directory -Force www | Out-Null; Copy-Item "$PSScriptRoot\win\*.exe" www\
[IO.File]::WriteAllText("$PWD\www\w", [IO.File]::ReadAllText("$PSScriptRoot\w.sh").Replace("`r", ""))
$web = Start-Process python -ArgumentList '-m', 'http.server', '8000', '--bind', '127.0.0.1', '--directory', "$PWD\www" -PassThru -WindowStyle Hidden -RedirectStandardError "$PWD\web.txt" -RedirectStandardOutput "$PWD\web2.txt"
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1
Press 'Settings*'; Start-Sleep 1; Say ("switch: " + (Find 'Straight drawing*').Current.Name); Press 'Straight drawing*'; Say ("switch: " + (Find 'Straight drawing*').Current.Name + ", file: " + (Test-Path "$ls\gamedraw.off")); Shot 'switch'; Press 'Straight drawing*'; Say ("switch: " + (Find 'Straight drawing*').Current.Name + ", file: " + (Test-Path "$ls\gamedraw.off")); Press 'Back'; Start-Sleep 1
Press 'Machine: *'; Press '*, 40 GB*'; if (Find 'Back') { Press 'Back' }; Start-Sleep 1
Press 'Start *'; Start-Sleep 75; [Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); [In]::Text('test'); [In]::Enter(); Start-Sleep 75; Shot 'desktop'; SwapFile 'while Mint runs'
[In]::Key(0x1B); [In]::Chord(0x11, 0x12, 0x54); Start-Sleep 14; [In]::Text('clear; wget -qO- 10.0.2.2:8000/w | sh'); [In]::Enter()
for ($i = 0; $i -lt 42; $i++) { Start-Sleep 9; if ($i % 2 -eq 0 -or $i -gt 14) { Shot ("run{0:d2}" -f $i) }; $w = Get-Content web.txt -ErrorAction SilentlyContinue | Select-String 'GET /end'; if ($w) { break } }
[Win]::Hot(0x51); Start-Sleep 25; [Win]::Hot(0x51); Start-Sleep 20; Shot 'end'
Get-Content web.txt, web2.txt -ErrorAction SilentlyContinue | Select-String 'swap_|groups_|end' | Select-Object -Last 6 | ForEach-Object { Say "web: $_" }
function Lines($f) { $h = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $h; $t = $r.ReadToEnd(); $r.Close(); $t -split "`n" }
foreach ($f in 'checks.log', 'qemu-out.txt') { if (Test-Path "$ls\$f") { Say $f; Lines "$ls\$f" | Select-String 'game:|traight|libraries for|settings for|rror|x3d|ready|egl:|memory: \d+ of|extra room|XBOXSWAP|disk:' | Select-Object -First 90 | ForEach-Object { $l = "$_".TrimEnd(); Write-Host ("XFF   " + $l.Substring(0, [Math]::Min(300, $l.Length))) } } }
Stop-Process -Id $web.Id
# the second disk for memory that Linux puts aside: it is there while the machine runs, and gone after the next start of the app
SwapFile 'after the run'
Get-Process XboxVmHost -ErrorAction SilentlyContinue | Stop-Process -Force; Start-Sleep 3; SwapFile 'app closed'
Start-Process "shell:AppsFolder\$fam!App"; Start-Sleep 14; SwapFile 'app open again'; Shot 'again'; Files


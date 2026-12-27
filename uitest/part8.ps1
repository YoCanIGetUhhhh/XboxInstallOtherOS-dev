# the mouse that changes by itself and the settings for Linux, in the installed Mint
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
function LogTail($re, $n) { Get-Content "$ls\checks.log" | Select-String $re | Select-Object -Last $n | ForEach-Object { Write-Host "XFF   $_" } }
CheckNetIsolation LoopbackExempt -a "-n=$fam" | Out-Null
New-Item -ItemType Directory -Force www | Out-Null; Copy-Item "$PSScriptRoot\game.py" www\g
$web = Start-Process python -ArgumentList '-m', 'http.server', '8000', '--bind', '127.0.0.1', '--directory', "$PWD\www" -PassThru -WindowStyle Hidden -RedirectStandardError "$PWD\web.txt" -RedirectStandardOutput "$PWD\web2.txt"
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1
Press 'Machine: *'; Press '*, 40 GB*'; if (Find 'Back') { Press 'Back' }; Start-Sleep 1
Press 'Start *'; Start-Sleep 75; [Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); Say ('arrow ' + [In]::Arrow()); [In]::Text('test'); [In]::Enter(); Start-Sleep 75; Shot 'desktop'
[In]::Key(0x1B); [In]::Chord(0x11, 0x12, 0x54); Start-Sleep 14; [In]::Text('clear; env | grep "PROTON\|TUNA"; ls -l /etc/profile.d/x* /etc/X11/Xsession.d/21*; python3 -c "$(wget -qO- 10.0.2.2:8000/g)"'); Shot 'typed'; [In]::Enter(); Start-Sleep 9; Shot 'game1'
Say ('in the game: arrow ' + [In]::Arrow()); LogTail 'ouse|arrow' 6
[In]::Move(9, 0, 40); Start-Sleep 1; [In]::Move(-9, 0, 40); Start-Sleep 1; [In]::Move(30, 0, 120); Start-Sleep 1; [In]::Move(-30, 0, 120); Start-Sleep 1; [In]::Button($true); [In]::Move(0, 5, 20); [In]::Button($false); Start-Sleep 1; Shot 'game2'; Say ('arrow ' + [In]::Arrow())
# M: only a hint, M again: the normal mouse by hand, M again: by itself
[Win]::Hot(0x4D); Start-Sleep 1; Shot 'hint'; [Win]::Hot(0x4D); Start-Sleep 1; Shot 'byhand'; Say ('normal by hand: arrow ' + [In]::Arrow()); [In]::Move(5, 5, 20); Start-Sleep 5; [Win]::Hot(0x4D); Start-Sleep 1; Shot 'itself'
# the game ends itself after 60 s: the pointer of Linux is there again
Start-Sleep 38; Say ('after the game: arrow ' + [In]::Arrow()); Shot 'after'; [In]::Move(4, 3, 30); Start-Sleep 1; Say ('moved: arrow ' + [In]::Arrow()); Shot 'moved'; LogTail 'ouse|arrow' 12
# by hand on the desktop: Linux's own pointer has to be there (the graphics card does not draw it)
[Win]::Hot(0x4D); Start-Sleep 1; [In]::Move(-6, -4, 30); Start-Sleep 1; Shot 'deskgames'; Say ('for games on the desktop: arrow ' + [In]::Arrow()); [Win]::Hot(0x4D); Start-Sleep 1; Shot 'desknormal'; Say ('normal: arrow ' + [In]::Arrow())
[In]::Move(6, 4, 30); Start-Sleep 1; Shot 'end1'
[Win]::Hot(0x51); Start-Sleep 25; [Win]::Hot(0x51); Start-Sleep 20; Shot 'end'
Get-Content web.txt, web2.txt -ErrorAction SilentlyContinue | Select-Object -Last 5 | ForEach-Object { Say "web: $_" }
foreach ($f in 'checks.log', 'qemu-out.txt') { if (Test-Path "$ls\$f") { Say $f; Get-Content "$ls\$f" | Select-String 'ouse|arrow|pointer|Command|settings for|time, |error' | Select-Object -First 70 | ForEach-Object { Write-Host "XFF   $_" } } }
Stop-Process -Id $web.Id

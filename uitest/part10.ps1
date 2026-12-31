# Does a moving mouse slow the virtual PC down?  A program like a game runs in the installed Mint: 2.5 minutes with a mouse that lies still, 2.5 with one
# that moves 125 times per second, 2.5 with 500 to 1000 times, then once more without.  The lines of the log for each minute tell the rest.
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Threading;
public static class In {
  [DllImport("user32.dll")] static extern short VkKeyScanW(char c);
  [DllImport("user32.dll")] static extern uint MapVirtualKeyW(uint c, uint t);
  [DllImport("user32.dll")] static extern void keybd_event(byte vk, byte scan, uint f, UIntPtr e);
  [DllImport("user32.dll")] static extern void mouse_event(uint f, int x, int y, uint d, UIntPtr e);
  [DllImport("winmm.dll")] static extern uint timeBeginPeriod(uint ms);
  static void K(byte vk, bool up) { keybd_event(vk, (byte)MapVirtualKeyW(vk, 0), up ? 2u : 0u, UIntPtr.Zero); Thread.Sleep(35); }
  public static void Text(string s) { foreach (char c in s) { short v = VkKeyScanW(c); if (v == -1) continue; bool sh = (v & 0x100) != 0; if (sh) K(0x10, false); K((byte)v, false); K((byte)v, true); if (sh) K(0x10, true); } }
  public static void Enter() { K(0x0D, false); K(0x0D, true); }
  public static void Key(byte vk) { K(vk, false); K(vk, true); }
  public static void Chord(byte a, byte b, byte c) { K(a, false); K(b, false); K(c, false); K(c, true); K(b, true); K(a, true); }
  // to and fro, one step of 2 every ms milliseconds
  public static int Wave(int seconds, int ms) { timeBeginPeriod(1); var w = System.Diagnostics.Stopwatch.StartNew(); int n = 0; while (w.Elapsed.TotalSeconds < seconds) { mouse_event(1, n / 100 % 2 == 0 ? 2 : -2, 0, 0, UIntPtr.Zero); n++; Thread.Sleep(ms); } return n; }
}
"@
CheckNetIsolation LoopbackExempt -a "-n=$fam" | Out-Null
New-Item -ItemType Directory -Force www | Out-Null; Copy-Item "$PSScriptRoot\win\*.exe" www\
[IO.File]::WriteAllText("$PWD\www\m", "cd /tmp; wget -q http://10.0.2.2:8000/load932.exe; export WINEDEBUG=-all WINEDLLOVERRIDES='mscoree,mshtml='; wineboot > /dev/null 2>&1; wget -qO- http://10.0.2.2:8000/start > /dev/null 2>&1; wine load932.exe 660 8 300 100 plain > o.txt 2>&1; tr -d '\r' < o.txt | tr ' ' '_' | grep pictures | while read l; do wget -qO- http://10.0.2.2:8000/r_`$l > /dev/null 2>&1; done; wget -qO- http://10.0.2.2:8000/end; sleep 200`n")
$web = Start-Process python -ArgumentList '-m', 'http.server', '8000', '--bind', '127.0.0.1', '--directory', "$PWD\www" -PassThru -WindowStyle Hidden -RedirectStandardError "$PWD\web.txt" -RedirectStandardOutput "$PWD\web2.txt"
$hw = [IntPtr](Win).Current.NativeWindowHandle; [Win]::MoveWindow($hw, 8, 8, 976, 579, $true) | Out-Null; [Win]::SetForegroundWindow($hw) | Out-Null; Start-Sleep 1
Press 'Machine: *'; Press '*, 40 GB*'; if (Find 'Back') { Press 'Back' }; Start-Sleep 1
Press 'Start *'; Start-Sleep 75; [Win]::SetForegroundWindow($hw) | Out-Null; [Win]::Click(400, 300); [In]::Text('test'); [In]::Enter(); Start-Sleep 75; Shot 'desktop'
[In]::Key(0x1B); [In]::Chord(0x11, 0x12, 0x54); Start-Sleep 14; [In]::Text('clear; wget -qO- 10.0.2.2:8000/m | sh'); [In]::Enter()
function Wait-For($re, $s) { for ($i = 0; $i -lt $s; $i++) { Start-Sleep 1; if (Get-Content web.txt -ErrorAction SilentlyContinue | Select-String $re) { return } }; Say "waited in vain for $re" }
Wait-For 'GET /start' 240; Start-Sleep 20; Shot 'game'; Say 'still'; Start-Sleep 150
[Win]::Click(300, 400); Say 'mouse, 125 a second'; $n = [In]::Wave(150, 7); Say "$n steps"
Shot 'moved'; Say 'mouse, as fast as it goes'; $n = [In]::Wave(150, 1); Say "$n steps"
Say 'still again'; Start-Sleep 130; Wait-For 'GET /end' 120; Shot 'end'
[Win]::Hot(0x51); Start-Sleep 25; [Win]::Hot(0x51); Start-Sleep 15
Get-Content web.txt | Select-String 'r_' | ForEach-Object { if ("$_" -match 'GET /r_(\S+)') { Say ("game: " + $Matches[1]) } }
function Lines($f) { $h = [IO.File]::Open($f, 'Open', 'Read', 'ReadWrite'); $r = New-Object IO.StreamReader $h; $t = $r.ReadToEnd(); $r.Close(); $t -split "`n" }
foreach ($f in 'checks.log', 'qemu-out.txt') { if (Test-Path "$ls\$f") { Say $f; Lines "$ls\$f" | Select-String '^time, minute|as Windows counts|the threads of the app|speed of a core|^Mouse|^main loop|the main thread did|the main thread waited|main thread was on|graphics thread was on|pinned|priority|QEMU main|^straight drawing: \d' | ForEach-Object { $l = "$_".TrimEnd(); Write-Host ("XFF   " + $l.Substring(0, [Math]::Min(420, $l.Length))) } } }
Stop-Process -Id $web.Id

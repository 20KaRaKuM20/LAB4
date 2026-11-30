# Runs both test programs, saves text output and window screenshots to ..\report_artifacts
param([string]$BuildDir = "")
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $BuildDir) { $BuildDir = Join-Path $root "out\build\x64-Debug" }
$out = Join-Path $root "report_artifacts"
New-Item -ItemType Directory -Force $out | Out-Null
"start $(Get-Date)" | Out-File (Join-Path $out "log.txt")

Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices; using System.Text;
public static class W {
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr hdc, uint f);
  [DllImport("user32.dll")] public static extern IntPtr FindWindow(string c, string t);
  [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int n);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  public delegate bool EnumProc(IntPtr h, IntPtr p);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr p);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
  [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
  public static IntPtr[] FindByPrefix(string prefix) {
    var list = new System.Collections.Generic.List<IntPtr>();
    EnumWindows((h, p) => {
      if (!IsWindowVisible(h)) return true;
      var sb = new StringBuilder(512); GetWindowText(h, sb, 512);
      if (sb.ToString().Contains(prefix)) list.Add(h);
      return true; }, IntPtr.Zero);
    return list.ToArray();
  }
  public static uint Pid(IntPtr h) { uint pid; GetWindowThreadProcessId(h, out pid); return pid; }
}
"@
[W]::SetProcessDPIAware() | Out-Null

function Save-Window([IntPtr]$h, [string]$png) {
  $r = New-Object W+RECT
  [W]::GetWindowRect($h, [ref]$r) | Out-Null
  $w = $r.R - $r.L; $hh = $r.B - $r.T
  $bmp = New-Object System.Drawing.Bitmap $w, $hh
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $hdc = $g.GetHdc(); [W]::PrintWindow($h, $hdc, 2) | Out-Null; $g.ReleaseHdc($hdc); $g.Dispose()
  $bmp.Save($png, [System.Drawing.Imaging.ImageFormat]::Png); $bmp.Dispose()
  "saved $png ($w x $hh)" | Out-File -Append (Join-Path $out "log.txt")
}

function Close-Prefix([string]$prefix) {
  foreach ($w in [W]::FindByPrefix($prefix)) { & taskkill.exe /PID ([W]::Pid($w)) /T /F 2>$null | Out-Null }
}
Close-Prefix "CAP_"   # leftovers from previous runs

function Shot([string]$exeDir, [string]$exe, [string]$arg, [string]$name, [int]$lines, [int]$waitSec) {
  $title = "CAP_" + $name + "_"
  $cmd = "/s /c `"title $title & mode con: cols=112 lines=$lines & cd /d `"$exeDir`" & $exe $arg & timeout /t 600 >nul`""
  $p = Start-Process conhost.exe -ArgumentList "cmd.exe $cmd" -PassThru
  $h = [IntPtr]::Zero
  for ($i = 0; $i -lt 50 -and $h -eq [IntPtr]::Zero; $i++) {
    Start-Sleep -Milliseconds 200
    $found = [W]::FindByPrefix($title); if ($found.Length -gt 0) { $h = $found[0] } }
  if ($h -eq [IntPtr]::Zero) { "window not found: $title" | Out-File -Append (Join-Path $out "log.txt") }
  else { Start-Sleep -Seconds $waitSec; Save-Window $h (Join-Path $out "$name.png") }
  & taskkill.exe /PID $p.Id /T /F 2>$null | Out-Null
  Close-Prefix $title
}

$d1 = Join-Path $BuildDir "Project1_Implicit"
$d2 = Join-Path $BuildDir "Project2_Explicit"

# 2) console screenshots
Shot $d1 "Project1_Implicit.exe" "--demo"    "p1_demo"   30 3
Shot $d2 "Project2_Explicit.exe" "--demo"    "p2_demo"   36 3
Shot $d1 "Project1_Implicit.exe" "--edge ED" "p1_edge_ED" 56 4
Shot $d1 "Project1_Implicit.exe" "--edge N"  "p1_edge_N"  56 4
Shot $d1 "Project1_Implicit.exe" "--edge F"  "p1_edge_F"  56 12
Shot $d2 "Project2_Explicit.exe" "--edge F"  "p2_edge_F"  56 12

# 3) Visual Studio window
$vs = Get-Process devenv -ErrorAction SilentlyContinue | Where-Object { $_.MainWindowHandle -ne 0 } | Select-Object -First 1
if ($vs) { Save-Window $vs.MainWindowHandle (Join-Path $out "vs_window.png") }

"done $(Get-Date)" | Out-File -Append (Join-Path $out "log.txt")

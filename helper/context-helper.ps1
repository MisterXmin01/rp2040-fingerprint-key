<#
.SYNOPSIS
  Optional helper for the Fingerprint Key: tells the device which window has focus.

.DESCRIPTION
  The device cannot see your screen. This script sends it one small number, such
  as 1 for "Windows is locked" or 2 for "Bitwarden is in front", so that one
  finger can type different passwords in different places.

  It never sees, receives or stores a password: the USB interface it uses is
  one-way, from the PC to the device. It needs no installation and no admin
  rights, and works in Windows PowerShell 5.1.

  Programs are recognised by the full path of their .exe file and never by the
  window title, because any website can set its title to "Bitwarden".

.PARAMETER DryRun
  Prints what would be sent. Works without the device.
.PARAMETER Once
  With -DryRun: print one line and exit.
.EXAMPLE
  powershell -ExecutionPolicy Bypass -File context-helper.ps1 -DryRun
#>
param([switch]$DryRun, [switch]$Once)
$ErrorActionPreference = 'Stop'

# --- Edit here ---------------------------------------------------------------
# Number = context on the setup page: 2 = Bitwarden app, 3..8 = Custom 1..6.
# (1 = Windows lock screen is detected automatically.)
# Use full paths. Avoid folders that other people or programs can write to.
$Programs = @{
    2 = @(
        "$env:LOCALAPPDATA\Programs\Bitwarden\Bitwarden.exe",
        "$env:ProgramFiles\Bitwarden\Bitwarden.exe"
    )
    # 3 = @("$env:ProgramFiles\KeePassXC\KeePassXC.exe")
}
# -----------------------------------------------------------------------------

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
using Microsoft.Win32.SafeHandles;

public static class FpKey {
  const ushort VID = 0x1209, PID = 0x0002;

  [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
  [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr w, out uint pid);
  [DllImport("kernel32.dll", SetLastError = true)] static extern IntPtr OpenProcess(uint access, bool inherit, uint pid);
  [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageNameW(IntPtr p, uint flags, StringBuilder s, ref uint n);
  [DllImport("wtsapi32.dll")] static extern bool WTSQuerySessionInformationW(IntPtr server, int session, int cls, out IntPtr buf, out uint bytes);
  [DllImport("wtsapi32.dll")] static extern void WTSFreeMemory(IntPtr p);

  // WTSSessionInfoEx: level (4 bytes), padding, session id, state, flags. Flag 0 = locked.
  public static bool Locked() {
    IntPtr buf; uint n;
    if (!WTSQuerySessionInformationW(IntPtr.Zero, -1, 25, out buf, out n)) return false;
    try { return n >= 20 && Marshal.ReadInt32(buf, 0) == 1 && Marshal.ReadInt32(buf, 16) == 0; }
    finally { WTSFreeMemory(buf); }
  }

  public static string ForegroundPath() {
    uint pid, n = 1024;
    IntPtr w = GetForegroundWindow();
    if (w == IntPtr.Zero || GetWindowThreadProcessId(w, out pid) == 0) return "";
    IntPtr p = OpenProcess(0x1000, false, pid);
    if (p == IntPtr.Zero) return "";
    try { var s = new StringBuilder((int)n); return QueryFullProcessImageNameW(p, 0, s, ref n) ? s.ToString() : ""; }
    finally { CloseHandle(p); }
  }

  [StructLayout(LayoutKind.Sequential)] struct IfData { public int Size; public Guid Class; public int Flags; public IntPtr R; }
  [StructLayout(LayoutKind.Sequential)] struct Attr { public int Size; public ushort Vid, Pid, Ver; }
  [StructLayout(LayoutKind.Sequential)] struct Caps { public ushort Usage, UsagePage, In, Out, Feature;
    [MarshalAs(UnmanagedType.ByValArray, SizeConst = 27)] public ushort[] Rest; }
  [DllImport("hid.dll")] static extern void HidD_GetHidGuid(out Guid g);
  [DllImport("hid.dll")] static extern bool HidD_GetAttributes(SafeFileHandle h, ref Attr a);
  [DllImport("hid.dll")] static extern bool HidD_GetPreparsedData(SafeFileHandle h, out IntPtr d);
  [DllImport("hid.dll")] static extern bool HidD_FreePreparsedData(IntPtr d);
  [DllImport("hid.dll")] static extern int HidP_GetCaps(IntPtr d, out Caps c);
  [DllImport("hid.dll")] static extern bool HidD_SetOutputReport(SafeFileHandle h, byte[] b, int n);
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode)] static extern IntPtr SetupDiGetClassDevsW(ref Guid g, IntPtr e, IntPtr w, int f);
  [DllImport("setupapi.dll")] static extern bool SetupDiEnumDeviceInterfaces(IntPtr s, IntPtr d, ref Guid g, int i, ref IfData o);
  [DllImport("setupapi.dll", CharSet = CharSet.Unicode)] static extern bool SetupDiGetDeviceInterfaceDetailW(IntPtr s, ref IfData i, IntPtr d, int n, out int need, IntPtr x);
  [DllImport("setupapi.dll")] static extern bool SetupDiDestroyDeviceInfoList(IntPtr s);
  [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateFileW(string n, uint a, uint sh, IntPtr s, uint c, uint f, IntPtr t);

  static SafeFileHandle device;

  static SafeFileHandle Find() {
    Guid g; HidD_GetHidGuid(out g);
    IntPtr set = SetupDiGetClassDevsW(ref g, IntPtr.Zero, IntPtr.Zero, 0x12);
    if (set == new IntPtr(-1)) return null;
    try {
      var d = new IfData(); d.Size = Marshal.SizeOf(typeof(IfData));
      for (int i = 0; SetupDiEnumDeviceInterfaces(set, IntPtr.Zero, ref g, i, ref d); i++) {
        int need;
        SetupDiGetDeviceInterfaceDetailW(set, ref d, IntPtr.Zero, 0, out need, IntPtr.Zero);
        IntPtr mem = Marshal.AllocHGlobal(need);
        try {
          Marshal.WriteInt32(mem, IntPtr.Size == 8 ? 8 : 6);
          if (!SetupDiGetDeviceInterfaceDetailW(set, ref d, mem, need, out need, IntPtr.Zero)) continue;
          string path = Marshal.PtrToStringUni(IntPtr.Add(mem, 4));
          var h = CreateFileW(path, 0, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
          if (h.IsInvalid) continue;
          var a = new Attr(); a.Size = Marshal.SizeOf(typeof(Attr));
          IntPtr pp; Caps c;
          if (HidD_GetAttributes(h, ref a) && a.Vid == VID && a.Pid == PID && HidD_GetPreparsedData(h, out pp)) {
            int ok = HidP_GetCaps(pp, out c);
            HidD_FreePreparsedData(pp);
            if (ok == 0x110000 && c.UsagePage == 0xFF00 && c.Usage == 2) return h;
          }
          h.Dispose();
        } finally { Marshal.FreeHGlobal(mem); }
      }
      return null;
    } finally { SetupDiDestroyDeviceInfoList(set); }
  }

  // Report: id 0, 'F', 'K', version 1, context, four zero bytes.
  public static bool Send(byte context) {
    if (device == null && (device = Find()) == null) return false;
    var b = new byte[] { 0, 0x46, 0x4B, 1, context, 0, 0, 0, 0 };
    if (HidD_SetOutputReport(device, b, b.Length)) return true;
    device.Dispose(); device = null;
    return false;
  }
}
'@

$lookup = @{}
foreach ($id in $Programs.Keys) {
    if ($id -lt 2 -or $id -gt 8) { throw "Context $id is not allowed. Use 2 to 8." }
    foreach ($path in $Programs[$id]) { $lookup[$path.ToLowerInvariant()] = [byte]$id }
}

function Get-FpContext {
    if ([FpKey]::Locked()) { return [byte]1 }
    $path = [FpKey]::ForegroundPath().ToLowerInvariant()
    if ($path -and $lookup.ContainsKey($path)) { return $lookup[$path] }
    return [byte]0
}

if ($DryRun) {
    do {
        "context $(Get-FpContext)  $([FpKey]::ForegroundPath())"
        if (-not $Once) { Start-Sleep -Milliseconds 700 }
    } until ($Once)
    exit
}

$last = 255; $sentAt = [Environment]::TickCount; $found = $null
while ($true) {
    $now = Get-FpContext
    # At once when something changes, otherwise as a sign of life. The device
    # forgets a hint after 1.5 seconds.
    if ($now -ne $last -or ([Environment]::TickCount - $sentAt) -ge 500) {
        $ok = [FpKey]::Send($now)
        if ($ok -ne $found) {
            if ($ok) { 'Device found. Leave this running.' } else { 'Waiting for the device (is "Choose the password by window" on?)' }
            $found = $ok
        }
        $last = $now; $sentAt = [Environment]::TickCount
        if (-not $ok) { Start-Sleep -Seconds 2 }
    }
    Start-Sleep -Milliseconds 100
}

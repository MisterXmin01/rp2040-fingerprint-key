// Talks to the Fingerprint Key. One way only: PC to device.
using System;
using System.Runtime.InteropServices;
using Microsoft.Win32.SafeHandles;

namespace FingerprintKey {

  public enum DeviceState { NotFound, AppModeOff, Setup, Ready }

  public static class Session {
    [DllImport("kernel32.dll")] static extern uint WTSGetActiveConsoleSessionId();
    [DllImport("kernel32.dll")] static extern bool ProcessIdToSessionId(int pid, out uint session);
    [DllImport("wtsapi32.dll")] static extern bool WTSQuerySessionInformationW(IntPtr server, int session, int cls, out IntPtr buf, out uint bytes);
    [DllImport("wtsapi32.dll")] static extern void WTSFreeMemory(IntPtr p);

    static readonly uint mine = Mine();
    static uint Mine() {
      uint s;
      using (var p = System.Diagnostics.Process.GetCurrentProcess()) return ProcessIdToSessionId(p.Id, out s) ? s : uint.MaxValue - 1;
    }
    // False after switching to another Windows user: their screen is not ours to describe.
    public static bool OnScreen() { return mine == WTSGetActiveConsoleSessionId(); }
    // WTSSessionInfoEx: level, padding, session id, state, flags. Flag 0 = locked.
    public static bool Locked() {
      IntPtr buf; uint n;
      if (!WTSQuerySessionInformationW(IntPtr.Zero, -1, 25, out buf, out n)) return false;
      try { return n >= 20 && Marshal.ReadInt32(buf, 0) == 1 && Marshal.ReadInt32(buf, 16) == 0; }
      finally { WTSFreeMemory(buf); }
    }
  }

  // One for the cable and one for Bluetooth, so that a slow radio link never holds up the cable.
  public sealed class Device {
    public readonly bool Bluetooth;
    public Device(bool bluetooth) { Bluetooth = bluetooth; }

    // Windows puts the ID of the Bluetooth keyboard service into the path.
    const string RadioPath = "{00001812-0000-1000-8000-00805f9b34fb}";
    const ushort Vid = 0x1209, PidPlain = 1, PidApp = 2, PidSetup = 3;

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
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern SafeFileHandle CreateFileW(string n, uint a, uint sh, IntPtr s, uint c, uint f, IntPtr t);

    SafeFileHandle handle;
    public volatile DeviceState State = DeviceState.NotFound;

    public void Look() {
      if (handle != null) return;
      var found = DeviceState.NotFound;
      Guid g; HidD_GetHidGuid(out g);
      IntPtr set = SetupDiGetClassDevsW(ref g, IntPtr.Zero, IntPtr.Zero, 0x12);
      if (set == new IntPtr(-1)) return;
      try {
        var d = new IfData(); d.Size = Marshal.SizeOf(typeof(IfData));
        for (int i = 0; handle == null && SetupDiEnumDeviceInterfaces(set, IntPtr.Zero, ref g, i, ref d); i++) {
          int need;
          SetupDiGetDeviceInterfaceDetailW(set, ref d, IntPtr.Zero, 0, out need, IntPtr.Zero);
          IntPtr mem = Marshal.AllocHGlobal(need);
          try {
            Marshal.WriteInt32(mem, IntPtr.Size == 8 ? 8 : 6);
            if (!SetupDiGetDeviceInterfaceDetailW(set, ref d, mem, need, out need, IntPtr.Zero)) continue;
            string path = Marshal.PtrToStringUni(IntPtr.Add(mem, 4));
            if (path.IndexOf(RadioPath, StringComparison.OrdinalIgnoreCase) >= 0 != Bluetooth) continue;
            var h = CreateFileW(path, 0, 3, IntPtr.Zero, 3, 0, IntPtr.Zero);
            if (h.IsInvalid) continue;
            var a = new Attr(); a.Size = Marshal.SizeOf(typeof(Attr));
            if (HidD_GetAttributes(h, ref a) && a.Vid == Vid) {
              if (a.Pid == PidPlain) found = DeviceState.AppModeOff;
              else if (a.Pid == PidSetup) found = DeviceState.Setup;
              else if (a.Pid == PidApp && IsOurInterface(h)) {
                handle = h;
                // A paired device stays listed while it is out of reach.
                if (!Bluetooth || Send(0, Field.None)) found = DeviceState.Ready;
                continue;
              }
            }
            h.Dispose();
          } finally { Marshal.FreeHGlobal(mem); }
        }
      } finally { SetupDiDestroyDeviceInfoList(set); }
      State = found;
    }

    static bool IsOurInterface(SafeFileHandle h) {
      IntPtr pp; Caps c;
      if (!HidD_GetPreparsedData(h, out pp)) return false;
      int ok = HidP_GetCaps(pp, out c);
      HidD_FreePreparsedData(pp);
      return ok == 0x110000 && c.UsagePage == 0xFF00 && c.Usage == 2;
    }

    // Report: id (0 on the cable, 2 over Bluetooth), 'F', 'K', version 2, place, field, three zero bytes.
    public bool Send(byte place, Field field) {
      if (handle == null) return false;
      var b = new byte[] { (byte)(Bluetooth ? 2 : 0), 0x46, 0x4B, 2, place, (byte)field, 0, 0, 0 };
      if (HidD_SetOutputReport(handle, b, b.Length)) return true;
      handle.Dispose(); handle = null; State = DeviceState.NotFound;
      return false;
    }
  }
}

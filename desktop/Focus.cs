// Finds out what has the cursor: which kind of field, in which program or on which
// website. Uses Windows UI Automation, the interface made for screen readers.
// It never reads what is in a field.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;
using System.Text.RegularExpressions;
using System.Threading;

namespace FingerprintKey {

  // Only the methods up to the last one we call are declared, in vtable order.
  [ComImport, Guid("30cbe57d-d9d0-452a-ab13-7ac5ac4825ee"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IUIAutomation {
    [return: MarshalAs(UnmanagedType.Bool)] bool CompareElements(IUIAutomationElement a, IUIAutomationElement b);
    void Skip2(); void Skip3();
    IUIAutomationElement ElementFromHandle(IntPtr window);
    void Skip5();
    IUIAutomationElement GetFocusedElement();
    void Skip7(); void Skip8(); void Skip9(); void Skip10(); void Skip11();
    IUIAutomationTreeWalker GetControlViewWalker();
    void Skip13(); void Skip14(); void Skip15(); void Skip16(); void Skip17(); void Skip18(); void Skip19(); void Skip20();
    [return: MarshalAs(UnmanagedType.IUnknown)] object CreatePropertyCondition(int property, [MarshalAs(UnmanagedType.Struct)] object value);
  }
  [ComImport, Guid("d22108aa-8ac5-49a5-837b-37bbb3d7591e"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IUIAutomationElement {
    void Skip1(); void Skip2();
    IUIAutomationElement FindFirst(int scope, [MarshalAs(UnmanagedType.IUnknown)] object condition);
    void Skip4(); void Skip5(); void Skip6(); void Skip7();
    [return: MarshalAs(UnmanagedType.Struct)] object GetCurrentPropertyValue(int property);
  }
  [ComImport, Guid("4042c624-389c-4afc-a630-9df854a541fc"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
  public interface IUIAutomationTreeWalker {
    IUIAutomationElement GetParentElement(IUIAutomationElement e);
    IUIAutomationElement GetFirstChildElement(IUIAutomationElement e);
    void Skip3();
    IUIAutomationElement GetNextSiblingElement(IUIAutomationElement e);
  }

  public enum Field : byte { None = 0, Password = 1, Text = 2 }

  public sealed class Focus {
    public Field Field;
    public string Program = "";  // full path
    public string Site = "";     // such as https://vault.bitwarden.com, empty outside a browser
    public int Tick = Environment.TickCount;
  }

  public sealed class FocusReader {
    const int ProcessId = 30002, ControlType = 30003, HasFocus = 30008, IsPassword = 30019, Value = 30045, IsReadOnly = 30046;
    const int ComboBox = 50003, Edit = 50004, Custom = 50025, Document = 50030, Window = 50032, Pane = 50033, Descendants = 4;

    [StructLayout(LayoutKind.Sequential)] struct GuiInfo { public int Size, Flags; public IntPtr Active, Focus, Capture, Menu, Move, Caret; public int L, T, R, B; }
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool GetGUIThreadInfo(uint thread, ref GuiInfo g);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, int pid);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
    static extern bool QueryFullProcessImageNameW(IntPtr p, uint flags, StringBuilder s, ref uint n);

    public readonly IUIAutomation Automation = (IUIAutomation)Activator.CreateInstance(
        Type.GetTypeFromCLSID(new Guid("ff48dba4-60ef-4201-aa87-54103eef594e")));
    readonly IUIAutomationTreeWalker walker;
    readonly object hasFocus;
    IntPtr searched; IUIAutomationElement found; int searchAgain;
    IUIAutomationElement lastElement; string lastSite = ""; int siteTick;

    public FocusReader() { walker = Automation.GetControlViewWalker(); hasFocus = Automation.CreatePropertyCondition(HasFocus, true); }

    public Focus Read() {
      if (GetForegroundWindow() == IntPtr.Zero) return new Focus();
      var g = new GuiInfo(); g.Size = Marshal.SizeOf(typeof(GuiInfo));
      if (GetGUIThreadInfo(0, ref g) && IsChromium(g.Focus)) {
        Focus f = InWindow(g.Focus);
        if (f.Field != Field.None) return f;
      }
      try { return Describe(Automation.GetFocusedElement()); }
      catch (Exception) { return new Focus(); }  // no access: elevated or protected windows
    }

    static bool IsChromium(IntPtr window) {
      var s = new StringBuilder(64);
      return window != IntPtr.Zero && GetClassNameW(window, s, 64) > 0 && s.ToString().StartsWith("Chrome_WidgetWin_");
    }

    // Asked what has the cursor, Chrome, Edge and Brave name the field in a web
    // page. For the small windows of extensions they only name the window itself.
    // So this looks inside the window, and remembers the result until it changes.
    public Focus InWindow(IntPtr window) {
      try {
        if (window == searched && found != null && True(found, HasFocus)) return Describe(found);
      } catch (Exception) { }  // the field is gone
      int start = Environment.TickCount;
      if (window == searched && found == null && start - searchAgain < 0) return new Focus();
      searched = window; found = null;
      try {
        IUIAutomationElement e = Automation.ElementFromHandle(window);
        for (int i = 0; i < 4 && e != null && found == null; i++) {
          e = e.FindFirst(Descendants, hasFocus);
          if (e == null) break;
          int type = Int(e, ControlType);
          if (type != Pane && type != Window && type != Custom) found = e;  // those are only wrappers
        }
        if (found != null) return Describe(found);
      } catch (Exception) { found = null; }
      int now = Environment.TickCount;
      searchAgain = now + Math.Min(1000, 8 * (now - start));  // go easy on very long pages
      return new Focus();
    }

    public Focus Describe(IUIAutomationElement e) {
      var f = new Focus();
      if (e == null) return f;
      f.Program = ProgramPath(Int(e, ProcessId));
      f.Field = FieldOf(e);
      if (f.Field != Field.None) f.Site = CachedSite(e);
      return f;
    }

    static Field FieldOf(IUIAutomationElement e) {
      if (True(e, IsPassword)) return Field.Password;
      int type = Int(e, ControlType);
      bool editable = type == Edit || type == Document || type == ComboBox;
      return editable && !True(e, IsReadOnly) ? Field.Text : Field.None;
    }

    string CachedSite(IUIAutomationElement e) {
      int now = Environment.TickCount;
      if (lastElement != null && now - siteTick < 1000 && Automation.CompareElements(e, lastElement)) return lastSite;
      lastSite = SiteOf(e); lastElement = e; siteTick = now;
      return lastSite;
    }

    // The browser reports the real address of every page and frame around the
    // field. All of them have to agree: a page can pretend to contain another
    // site, but it cannot hide that it is itself the outermost one.
    string SiteOf(IUIAutomationElement e) {
      string site = "";
      bool outermostKnown = false, mixed = false;
      for (int i = 0; i < 200 && (e = walker.GetParentElement(e)) != null; i++) {
        if (Int(e, ControlType) != Document) continue;
        string origin = Origin(e.GetCurrentPropertyValue(Value) as string);
        outermostKnown = origin != "";
        if (origin == null) mixed = true;
        else if (origin != "") { if (site != "" && site != origin) mixed = true; site = origin; }
      }
      return mixed || !outermostKnown ? "" : site;
    }

    // "" for no address, null for something that is not one.
    public static string Origin(string address) {
      if (string.IsNullOrEmpty(address)) return "";
      Uri u;
      if (!Uri.TryCreate(address, UriKind.Absolute, out u) || u.Host == "" || u.IsFile) return null;
      return (u.Scheme + "://" + u.Host + (u.IsDefaultPort || u.Port < 0 ? "" : ":" + u.Port)).ToLowerInvariant();
    }

    static int Int(IUIAutomationElement e, int id) { object v = e.GetCurrentPropertyValue(id); return v is int ? (int)v : 0; }
    static bool True(IUIAutomationElement e, int id) { object v = e.GetCurrentPropertyValue(id); return v is bool && (bool)v; }

    public static string ProgramPath(int pid) {
      IntPtr p = pid == 0 ? IntPtr.Zero : OpenProcess(0x1000, false, pid);
      if (p == IntPtr.Zero) return "";
      try { uint n = 1024; var s = new StringBuilder((int)n); return QueryFullProcessImageNameW(p, 0, s, ref n) ? s.ToString() : ""; }
      finally { CloseHandle(p); }
    }
  }

  // Which program or website belongs to which place on the setup page.
  public sealed class Rules {
    public static readonly string[] PlaceNames = { "", "Windows lock screen", "Bitwarden",
      "Custom 1", "Custom 2", "Custom 3", "Custom 4", "Custom 5", "Custom 6" };
    const string Defaults =
      "2=%LOCALAPPDATA%\\Programs\\Bitwarden\\Bitwarden.exe\n" +
      "2=%ProgramFiles%\\Bitwarden\\Bitwarden.exe\n" +
      "2=%ProgramFiles%\\WindowsApps\\8bitSolutionsLLC.bitwardendesktop__h4e712dmw3xyy\\app\\Bitwarden.exe\n" +
      "2=chrome-extension://nngceckbapebfimnlniiiahkandclblb\n" +   // Chrome web store
      "2=chrome-extension://jbkfoedolllekgbhcbcoahefnbanhhlh\n" +   // Edge add-ons
      "2=https://vault.bitwarden.com\n" +
      "2=https://vault.bitwarden.eu\n";

    static readonly Dictionary<string, string> Friendly = new Dictionary<string, string> {
      { "chrome-extension://nngceckbapebfimnlniiiahkandclblb", "Bitwarden extension (Brave, Chrome)" },
      { "chrome-extension://jbkfoedolllekgbhcbcoahefnbanhhlh", "Bitwarden extension (Edge)" } };
    public static string Show(string target) { string s; return Friendly.TryGetValue(target, out s) ? s : target; }

    public sealed class Rule { public byte Place; public string Target; public bool IsSite { get { return Target.Contains("://"); } } }
    public readonly List<Rule> All = new List<Rule>();

    public static Rules Default() { return Parse(Defaults); }
    public static Rules Parse(string text) {
      var r = new Rules();
      foreach (string line in text.Split('\n')) {
        Match m = Regex.Match(line.Trim(), @"^([2-8])=(.+)$");
        if (m.Success) r.Add(byte.Parse(m.Groups[1].Value), m.Groups[2].Value);
      }
      return r;
    }
    // The form a target is stored in, or null if it is neither an address nor a full path.
    public static string Clean(string target) {
      target = Environment.ExpandEnvironmentVariables(target.Trim());
      if (target.Contains("://")) { target = FocusReader.Origin(target); return target == "" ? null : target; }
      return Regex.IsMatch(target, @"^([A-Za-z]:\\|\\\\)[^\r\n]+$") ? Normal(target) : null;
    }
    // Every program or website has one place, so this replaces an older rule for it.
    public void Add(byte place, string target) {
      target = Clean(target);
      if (target == null) return;
      All.RemoveAll(x => string.Equals(x.Target, target, StringComparison.OrdinalIgnoreCase));
      All.Add(new Rule { Place = place, Target = target });
    }
    public List<Rule> Sorted() {
      var l = new List<Rule>(All);
      l.Sort((a, b) => a.Place != b.Place ? a.Place.CompareTo(b.Place) : string.CompareOrdinal(a.Target, b.Target));
      return l;
    }
    public override string ToString() {
      var s = new StringBuilder();
      foreach (Rule r in Sorted()) s.Append(r.Place).Append('=').Append(r.Target).Append("\r\n");
      return s.ToString();
    }
    public byte PlaceOf(Focus f) {
      string program = Normal(f.Program);
      foreach (Rule r in All) if (r.IsSite && f.Site != "" && r.Target == f.Site) return r.Place;
      foreach (Rule r in All) if (!r.IsSite && string.Equals(r.Target, program, StringComparison.OrdinalIgnoreCase)) return r.Place;
      return 0;
    }
    // Store apps have their version in the path: Name_1.2.3_x64__id becomes Name__id.
    static string Normal(string path) {
      return Regex.Replace(path, @"(\\WindowsApps\\[^\\_]+)_[^\\]*__([^\\]+\\)", "$1__$2", RegexOptions.IgnoreCase);
    }
  }
}

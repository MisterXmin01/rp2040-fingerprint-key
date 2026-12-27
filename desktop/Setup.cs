// Installing, starting with Windows, uninstalling.
using System;
using System.ComponentModel;
using System.Diagnostics;
using System.Drawing;
using System.IO;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

namespace FingerprintKey {

  public enum Startup { No, Me, Everyone }

  // Where the app can be installed: for one Windows user, or for the whole PC.
  public sealed class Scope {
    const string RunKey = @"Software\Microsoft\Windows\CurrentVersion\Run";
    const string UninstallKey = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\FingerprintKey";
    readonly RegistryKey root;
    readonly string dir, shortcut;
    public readonly string Exe;

    public Scope(RegistryKey root, string programs, string startMenu) {
      this.root = root;
      dir = Path.Combine(programs, "FingerprintKey");
      Exe = Path.Combine(dir, "FingerprintKey.exe");
      shortcut = Path.Combine(startMenu, Program.Name + ".lnk");
    }
    static string Folder(Environment.SpecialFolder f) { return Environment.GetFolderPath(f); }
    public static readonly Scope User = new Scope(Registry.CurrentUser,
        Path.Combine(Folder(Environment.SpecialFolder.LocalApplicationData), "Programs"), Folder(Environment.SpecialFolder.Programs));
    // Only administrators can write here. That matters: a program that starts for
    // everyone must not be replaceable by any one user.
    public static readonly Scope Machine = new Scope(Registry.LocalMachine,
        Folder(Environment.SpecialFolder.ProgramFiles), Folder(Environment.SpecialFolder.CommonPrograms));

    public bool Installed { get { return File.Exists(Exe); } }
    public bool IsRunningCopy { get { return string.Equals(Application.ExecutablePath, Exe, StringComparison.OrdinalIgnoreCase); } }

    public bool Autostart { get { using (var k = root.OpenSubKey(RunKey)) return k != null && k.GetValue("FingerprintKey") != null; } }
    public void SetAutostart(string exe) {
      if (exe == null && !Autostart) return;
      using (var k = root.CreateSubKey(RunKey))
        if (exe != null) k.SetValue("FingerprintKey", "\"" + exe + "\" --tray"); else k.DeleteValue("FingerprintKey", false);
    }

    public void Install(string source) {
      Directory.CreateDirectory(dir);
      byte[] program = File.ReadAllBytes(source);
      Retry(() => { if (File.Exists(Exe)) File.SetAttributes(Exe, FileAttributes.Normal); File.WriteAllBytes(Exe, program); });
      dynamic shell = Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell"));
      dynamic link = shell.CreateShortcut(shortcut);
      link.TargetPath = Exe;
      link.Save();
      using (var k = root.CreateSubKey(UninstallKey)) {
        k.SetValue("DisplayName", Program.Name);
        k.SetValue("DisplayVersion", Assembly.GetExecutingAssembly().GetName().Version.ToString(3));
        k.SetValue("DisplayIcon", Exe);
        k.SetValue("Publisher", "rp2040-fingerprint-key (open source)");
        k.SetValue("InstallLocation", dir);
        k.SetValue("UninstallString", "\"" + Exe + "\" --uninstall");
        k.SetValue("NoModify", 1); k.SetValue("NoRepair", 1);
      }
    }

    public void Remove() {
      SetAutostart(null);
      root.DeleteSubKeyTree(UninstallKey, false);
      if (File.Exists(shortcut)) File.Delete(shortcut);
      if (!Directory.Exists(dir)) return;
      if (IsRunningCopy) DeleteLater();
      else {
        if (Installed) Retry(() => File.Delete(Exe));
        if (Directory.GetFileSystemEntries(dir).Length == 0) Directory.Delete(dir);
      }
    }

    // A running program cannot delete itself, so this waits for it to end. Full
    // paths, because this may run as administrator.
    void DeleteLater() {
      string sys = Environment.SystemDirectory;
      Process.Start(new ProcessStartInfo(Path.Combine(sys, "cmd.exe"),
          "/c (for /L %i in (1,1,20) do @if exist \"" + Exe + "\" (" + Path.Combine(sys, "ping.exe") + " -n 2 127.0.0.1 >nul & del \"" + Exe + "\" 2>nul)) & rmdir \"" + dir + "\"")
          { CreateNoWindow = true, UseShellExecute = false, WorkingDirectory = sys });
    }

    static void Retry(Action a) {
      for (int i = 0; ; i++) {
        try { a(); return; }
        catch (IOException) { if (i == 10) throw; }
        catch (UnauthorizedAccessException) { if (i == 10) throw; }  // still running
        Thread.Sleep(300);
      }
    }
  }

  public static class Setup {
    public static Startup Current {
      get { return Scope.Machine.Autostart ? Startup.Everyone : Scope.User.Autostart ? Startup.Me : Startup.No; }
    }

    // False if the administrator prompt was declined; then nothing has changed.
    public static bool SetStartup(Startup want) {
      if (want == Startup.Everyone) {
        if (!AsAdmin("startup-on")) return false;
        Scope.User.SetAutostart(null);
        // The copy for everyone takes over and removes the one for this user.
        if (!Scope.Machine.IsRunningCopy) Process.Start(Scope.Machine.Exe, "--replace");
        return true;
      }
      if (Scope.Machine.Autostart && !AsAdmin("startup-off")) return false;
      Scope.User.SetAutostart(want == Startup.Me ? Application.ExecutablePath : null);
      return true;
    }

    // Windows asks for approval, then a second copy of this program does the one
    // thing it is told and ends. The app itself never runs as administrator.
    static bool AsAdmin(string what) {
      try {
        using (var p = Process.Start(new ProcessStartInfo(Application.ExecutablePath, "--admin " + what) { Verb = "runas", UseShellExecute = true })) {
          p.WaitForExit();
          return p.ExitCode == 0;
        }
      } catch (Win32Exception e) { if (e.NativeErrorCode == 1223) return false; throw; }
    }
    public static int Admin(string what) {
      Scope pc = Scope.Machine;
      try {
        if (what == "startup-off") pc.SetAutostart(null);
        else if (what == "remove") { EndOtherSessions(); pc.Remove(); }
        else if (what == "install" || what == "startup-on") {
          if (!pc.IsRunningCopy) { EndOtherSessions(); pc.Install(Application.ExecutablePath); }
          if (what == "startup-on") pc.SetAutostart(pc.Exe);
        } else return 2;
        return 0;
      } catch (Exception e) { Error(e); return 1; }
    }
    // Other people may be signed in with the app running, which locks the file.
    static void EndOtherSessions() {
      int mine; using (var me = Process.GetCurrentProcess()) mine = me.SessionId;
      foreach (Process p in Process.GetProcessesByName("FingerprintKey"))
        using (p)
          if (p.SessionId != mine && string.Equals(FocusReader.ProgramPath(p.Id), Scope.Machine.Exe, StringComparison.OrdinalIgnoreCase))
            try { p.Kill(); p.WaitForExit(2000); } catch (Win32Exception) { } catch (InvalidOperationException) { }
    }

    public static void Install() {
      bool forAll = Scope.Machine.Installed, update = forAll || Scope.User.Installed;
      if (!AskInstall(update, ref forAll)) return;
      try {
        bool ran = Program.StopRunning();
        if (forAll) {
          bool keepOff = Scope.Machine.Installed && !Scope.Machine.Autostart;
          if (AsAdmin(keepOff ? "install" : "startup-on")) Process.Start(Scope.Machine.Exe, "--replace");
          else if (ran) Process.Start(Scope.Machine.Installed ? Scope.Machine.Exe : Scope.User.Exe, "--tray");
        } else {
          Scope.User.Install(Application.ExecutablePath);
          if (!update) Scope.User.SetAutostart(Scope.User.Exe);
          Process.Start(Scope.User.Exe);
        }
      } catch (Exception e) { Error(e); }
    }

    static bool AskInstall(bool update, ref bool forAll) {
      using (var f = new Dialog(update ? "Update" : "Install", update ? "Update" : "Install")) {
        f.Add(new Label { AutoSize = true, MaximumSize = new Size(430, 0), Text = (update ? "Update the Fingerprint Key app on this PC?" : "Install the Fingerprint Key app?") +
            "\n\nIt tells your device whether a password field is selected, and in which program. It never sees your passwords and does not use the internet." +
            "\n\nIt starts together with Windows. You can change that in the app and remove it under Settings > Apps." });
        var me = new RadioButton { Text = "Only for me", AutoSize = true, Checked = true, Margin = new Padding(3, 12, 3, 0) };
        var all = new RadioButton { Text = "For all users of this PC (needs administrator approval)", AutoSize = true };
        if (forAll) f.Add(new Label { AutoSize = true, Margin = new Padding(3, 12, 3, 0), Text = "It is installed for all users, so Windows will ask for administrator approval." });
        else { f.Add(me); f.Add(all); }
        f.StartPosition = FormStartPosition.CenterScreen;
        f.ShowInTaskbar = true;
        if (f.ShowDialog() != DialogResult.OK) return false;
        forAll = forAll || all.Checked;
        return true;
      }
    }

    public static void Uninstall() {
      if (MessageBox.Show("Remove the Fingerprint Key app from this PC?\n\nThe device keeps its passwords. In app mode it stops typing until " +
          "the app is back or you turn app mode off in setup.", Program.Name, MessageBoxButtons.YesNo, MessageBoxIcon.Question) != DialogResult.Yes) return;
      try {
        bool ran = Program.StopRunning();
        if (Scope.Machine.Installed && !AsAdmin("remove")) {
          if (ran) Process.Start(Application.ExecutablePath, "--tray");
          return;
        }
        Scope.User.Remove();
        Program.DeleteRules();
      } catch (Exception e) { Error(e); }
    }

    static void Error(Exception e) { MessageBox.Show("That did not work: " + e.Message, Program.Name, MessageBoxButtons.OK, MessageBoxIcon.Error); }
  }
}

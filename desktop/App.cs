// Window and tray icon.
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Reflection;
using System.Threading;
using System.Windows.Forms;

[assembly: AssemblyTitle("Fingerprint Key")]
[assembly: AssemblyProduct("Fingerprint Key")]
[assembly: AssemblyDescription("Tells the Fingerprint Key whether a password field is selected")]
[assembly: AssemblyVersion("0.3.0.0")]
[assembly: AssemblyFileVersion("0.3.0.0")]

namespace FingerprintKey {

  // One thread asks Windows what has the cursor, one per connection tells the device.
  // If a program hangs and the first gets stuck, the others report "nothing".
  public sealed class Engine {
    const int Stale = 700, Beat = 400;
    readonly Device cable = new Device(false), radio = new Device(true);
    public volatile Focus Now = new Focus();
    public volatile Focus LastPassword;
    public volatile Rules Rules;

    public void Start() {
      new Thread(ReadLoop) { IsBackground = true, Name = "focus" }.Start();
      foreach (Device d in new[] { cable, radio }) { Device to = d; new Thread(() => SendLoop(to)) { IsBackground = true, Name = "device" }.Start(); }
    }
    public DeviceState State { get { return radio.State == DeviceState.Ready ? DeviceState.Ready : cable.State; } }
    public bool OverBluetooth { get { return radio.State == DeviceState.Ready && cable.State != DeviceState.Ready; } }
    void ReadLoop() {
      var reader = new FocusReader();
      for (int n = 1; ; n++) {
        if (n % 600 == 0) GC.Collect();  // lets go of Windows' objects, which look tiny to .NET
        Focus f = Session.OnScreen() && !Session.Locked() ? reader.Read() : new Focus();
        if (f.Field == Field.Password) LastPassword = f;
        Now = f;
        Thread.Sleep(State == DeviceState.Ready ? 80 : 400);
      }
    }
    void SendLoop(Device device) {
      int sent = Environment.TickCount, looked = sent - 5000, last = -1;
      for (;;) {
        int now = Environment.TickCount;
        if (device.State != DeviceState.Ready && now - looked >= 1500) { device.Look(); looked = now; last = -1; }
        if (device.State == DeviceState.Ready && Session.OnScreen()) {
          byte place = 0; Field field = Field.None;
          Focus f = Now;
          if (Session.Locked()) place = 1;
          else if (now - f.Tick < Stale) { place = Rules.PlaceOf(f); field = f.Field; }
          int what = place | (int)field << 8;
          if (what != last || now - sent >= Beat) { device.Send(place, field); last = what; sent = now; }
        }
        Thread.Sleep(40);
      }
    }
  }

  public static class Program {
    public const string Name = "Fingerprint Key";
    static readonly string Data = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "FingerprintKey");
    static readonly string RulesFile = Path.Combine(Data, "rules.txt");
    const string Only = @"Local\FingerprintKey";
    static EventWaitHandle show, quit;

    [STAThread]
    public static int Main(string[] args) {
      Application.EnableVisualStyles();
      Application.SetCompatibleTextRenderingDefault(false);
      string arg = args.Length > 0 ? args[0] : "";
      if (arg == "--admin") return Setup.Admin(args.Length > 1 ? args[1] : "");
      show = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\FingerprintKey.Show");
      quit = new EventWaitHandle(false, EventResetMode.AutoReset, @"Local\FingerprintKey.Quit");
      if (arg == "--uninstall") { Setup.Uninstall(); return 0; }
      bool installed = Scope.User.IsRunningCopy || Scope.Machine.IsRunningCopy;
      if (!installed && arg != "--portable") { Setup.Install(); return 0; }

      bool first;
      using (var only = new Mutex(true, Only, out first)) {
        if (!first && arg == "--replace") first = TakeOver(only);
        if (!first) { if (arg != "--tray") show.Set(); return 0; }
        if (arg == "--replace" && Scope.Machine.IsRunningCopy)
          try { Scope.User.Remove(); } catch (IOException) { } catch (UnauthorizedAccessException) { }
        if (installed) Scope.User.Modernize();
        var engine = new Engine { Rules = LoadRules() };
        engine.Start();
        var form = new MainForm(engine, installed);
        IntPtr created = form.Handle;  // so that BeginInvoke works while hidden
        new Thread(() => { while (true) { show.WaitOne(); form.BeginInvoke((Action)form.Open); } }) { IsBackground = true }.Start();
        new Thread(() => { quit.WaitOne(); form.BeginInvoke((Action)Application.Exit); }) { IsBackground = true }.Start();
        if (arg != "--tray") form.Open();
        Application.Run();
        form.Dispose();
      }
      return 0;
    }

    // Asks the running app to quit and waits for it.
    static bool TakeOver(Mutex only) {
      quit.Set();
      bool mine;
      try { mine = only.WaitOne(5000); } catch (AbandonedMutexException) { mine = true; }
      quit.Reset();
      return mine;
    }
    // True if the app was running.
    public static bool StopRunning() {
      Mutex only;
      if (!Mutex.TryOpenExisting(Only, out only)) return false;
      using (only) if (TakeOver(only)) only.ReleaseMutex();
      return true;
    }

    static Rules LoadRules() {
      try { return File.Exists(RulesFile) ? Rules.Parse(File.ReadAllText(RulesFile)) : Rules.Default(); }
      catch (IOException) { return Rules.Default(); }
    }
    public static void SaveRules(Rules r) { Directory.CreateDirectory(Data); File.WriteAllText(RulesFile, r.ToString()); }
    public static void DeleteRules() {
      if (File.Exists(RulesFile)) File.Delete(RulesFile);
      if (Directory.Exists(Data) && Directory.GetFileSystemEntries(Data).Length == 0) Directory.Delete(Data);
    }
  }

  // A small window with rows of controls, one main button and Cancel.
  public sealed class Dialog : Form {
    readonly TableLayoutPanel rows = new TableLayoutPanel { AutoSize = true, AutoSizeMode = AutoSizeMode.GrowAndShrink, ColumnCount = 1, Padding = new Padding(14, 14, 14, 8) };
    public Func<bool> Check = () => true;

    public Dialog(string title, string button) {
      Text = title; Font = new Font("Segoe UI", 9.75f); BackColor = SystemColors.Window;
      FormBorderStyle = FormBorderStyle.FixedDialog; MinimizeBox = MaximizeBox = ShowInTaskbar = false;
      StartPosition = FormStartPosition.CenterParent;
      AutoScaleMode = AutoScaleMode.Dpi; AutoScaleDimensions = new SizeF(96, 96);
      AutoSize = true; AutoSizeMode = AutoSizeMode.GrowAndShrink;
      Button ok = Btn(button), no = Btn("Cancel");
      no.DialogResult = DialogResult.Cancel;
      ok.Click += delegate { if (Check()) DialogResult = DialogResult.OK; };
      var buttons = new FlowLayoutPanel { AutoSize = true, Anchor = AnchorStyles.Right, Margin = new Padding(0, 14, 0, 0) };
      buttons.Controls.Add(ok); buttons.Controls.Add(no);
      AcceptButton = ok; CancelButton = no;
      Controls.Add(rows);
      Load += delegate { rows.Controls.Add(buttons); };
    }
    public void Add(Control c) { rows.Controls.Add(c); }
    public static Button Btn(string text) { return new Button { Text = text, AutoSize = true, Padding = new Padding(8, 2, 8, 2), FlatStyle = FlatStyle.System }; }
  }

  // Edits happen on a draft. The device only hears about them after "Save and apply".
  public class MainForm : Form {
    readonly NotifyIcon tray = new NotifyIcon();
    readonly Engine engine;
    readonly Label status = new Label(), now = new Label(), unsaved = new Label();
    readonly ListView list = new ListView();
    readonly ComboBox startup = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 240 };
    readonly Button edit = Dialog.Btn("Edit…"), remove = Dialog.Btn("Remove"), save = Dialog.Btn("Save and apply"), discard = Dialog.Btn("Discard");
    readonly System.Windows.Forms.Timer timer = new System.Windows.Forms.Timer { Interval = 300 };
    readonly Icon good = Draw(Color.FromArgb(22, 150, 110)), idle = Draw(Color.Gray);
    readonly string self = Application.ExecutablePath;
    string lastSite = "https://";
    Rules draft;
    Startup startsNow;

    public MainForm(Engine e, bool installed) {
      engine = e;
      Text = Program.Name; Icon = good; Font = new Font("Segoe UI", 9.75f);
      AutoScaleMode = AutoScaleMode.Dpi; AutoScaleDimensions = new SizeF(96, 96);
      ClientSize = new Size(640, 540); MinimumSize = new Size(560, 460); StartPosition = FormStartPosition.CenterScreen;
      BackColor = SystemColors.Window; MaximizeBox = false;

      var grid = new TableLayoutPanel { Dock = DockStyle.Fill, Padding = new Padding(16), ColumnCount = 1 };
      for (int i = 0; i < 8; i++) grid.RowStyles.Add(i == 3 ? new RowStyle(SizeType.Percent, 100) : new RowStyle());
      status.AutoSize = now.AutoSize = true;
      status.Font = new Font(Font.FontFamily, 13f, FontStyle.Bold);
      now.Margin = new Padding(3, 4, 3, 14);
      grid.Controls.Add(status); grid.Controls.Add(now);
      grid.Controls.Add(new Label { AutoSize = true, MaximumSize = new Size(600, 0), Text = "Programs and websites that get their own password. Double-click one to change it. " +
          "Which password a place stands for is set per finger in the device's setup." });

      list.Dock = DockStyle.Fill; list.View = View.Details; list.FullRowSelect = true; list.HideSelection = false; list.HeaderStyle = ColumnHeaderStyle.Nonclickable;
      list.Columns.Add("Place", 110); list.Columns.Add("Program or website", 440);
      list.Resize += delegate { list.Columns[1].Width = Math.Max(100, list.ClientSize.Width - list.Columns[0].Width - 4); };
      list.SelectedIndexChanged += delegate { Buttons(); };
      list.ItemActivate += delegate { Edit(); };
      list.KeyDown += (s, a) => { if (a.KeyCode == Keys.Delete) RemoveSelected(); };
      grid.Controls.Add(list);

      var row = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0) };
      Button program = Dialog.Btn("Add program…"), site = Dialog.Btn("Add website…");
      program.Click += delegate { AddProgram(program); };
      site.Click += delegate { Ask(null, lastSite, 3, true); };
      edit.Click += delegate { Edit(); };
      remove.Click += delegate { RemoveSelected(); };
      row.Controls.AddRange(new Control[] { program, site, edit, remove });
      grid.Controls.Add(row);

      var start = new FlowLayoutPanel { AutoSize = true, Margin = new Padding(0, 12, 0, 6) };
      start.Controls.Add(new Label { Text = "Start with Windows", AutoSize = true, Margin = new Padding(3, 7, 8, 0) });
      startup.Items.AddRange(new object[] { "Off", "Only for me", "For all users of this PC" });  // order of enum Startup
      startup.Enabled = installed;
      startup.SelectedIndexChanged += delegate { Buttons(); };
      start.Controls.Add(startup);
      grid.Controls.Add(start);
      grid.Controls.Add(new Label { AutoSize = true, MaximumSize = new Size(600, 0), ForeColor = SystemColors.GrayText, Text = "This app never sees your passwords. It only sends the device the place and the kind of field." });

      var bottom = new FlowLayoutPanel { AutoSize = true, Anchor = AnchorStyles.Right, Margin = new Padding(0, 12, 0, 0) };
      unsaved.Text = "Unsaved changes"; unsaved.AutoSize = true; unsaved.Margin = new Padding(3, 8, 8, 0);
      save.Click += delegate { Save(); };
      discard.Click += delegate { Reload(); };
      bottom.Controls.AddRange(new Control[] { unsaved, discard, save });
      grid.Controls.Add(bottom);
      Controls.Add(grid);

      tray.Icon = idle; tray.Text = Program.Name; tray.Visible = true;
      tray.ContextMenuStrip = new ContextMenuStrip();
      tray.ContextMenuStrip.Items.Add("Open", null, delegate { Open(); });
      tray.ContextMenuStrip.Items.Add("Quit", null, delegate { if (LeaveChanges()) Application.Exit(); });
      tray.MouseClick += (s, a) => { if (a.Button == MouseButtons.Left) Open(); };
      timer.Tick += delegate { Refill(); }; timer.Start();
      Reload();
      Refill();
    }

    public void Open() { Show(); WindowState = FormWindowState.Normal; Activate(); }
    protected override void OnFormClosing(FormClosingEventArgs e) {
      if (e.CloseReason == CloseReason.UserClosing) { e.Cancel = true; if (LeaveChanges()) Hide(); }
      base.OnFormClosing(e);
    }
    protected override void Dispose(bool disposing) {
      if (disposing) { timer.Dispose(); tray.Dispose(); }  // in this order: the timer updates the icon
      base.Dispose(disposing);
    }

    void Refill() {
      DeviceState d = engine.State;
      Icon icon = d == DeviceState.Ready ? good : idle;
      if (tray.Icon != icon) tray.Icon = icon;
      string s = d == DeviceState.Ready ? (engine.OverBluetooth ? "Device connected (Bluetooth)" : "Device connected")
               : d == DeviceState.Setup ? "Device is in setup"
               : d == DeviceState.AppModeOff ? "Device types without the app"
               : "Device not found";
      if (status.Text != s) { status.Text = s; tray.Text = Program.Name + ": " + s; }
      if (!Visible) return;
      Focus f = engine.Now;
      if (f.Site != "") lastSite = f.Site;
      string text;
      if (d == DeviceState.AppModeOff) text = "Turn on “With the desktop app” in the device's setup to use this app.";
      else if (string.Equals(f.Program, self, StringComparison.OrdinalIgnoreCase)) return;  // keep showing the previous window
      else {
        Focus p = engine.LastPassword;
        text = "Now: " + (f.Field == Field.Password ? "password field" : f.Field == Field.Text ? "text field" : "no input field") + Where(f)
             + "\nLast password field: " + (p == null ? "none yet" : Where(p).Substring(4));
      }
      if (now.Text != text) now.Text = text;
    }

    string Where(Focus f) {
      byte place = engine.Rules.PlaceOf(f);
      return " in " + (f.Site != "" ? Rules.Show(f.Site) : f.Program != "" ? Path.GetFileName(f.Program) : "an unknown program")
           + (place == 0 ? "" : ", place: " + Rules.PlaceNames[place]);
    }

    // --- draft, save, discard ---

    bool Dirty { get { return draft.ToString() != engine.Rules.ToString() || startup.SelectedIndex != (int)startsNow; } }

    void Reload() {
      draft = Rules.Parse(engine.Rules.ToString());
      startsNow = Setup.Current;
      startup.SelectedIndex = (int)startsNow;
      Fill(null);
    }
    void Fill(string select) {
      list.BeginUpdate();
      list.Items.Clear();
      foreach (Rules.Rule r in draft.Sorted()) {
        ListViewItem i = list.Items.Add(new ListViewItem(new[] { Rules.PlaceNames[r.Place], Rules.Show(r.Target) }) { Tag = r });
        if (r.Target == select) { i.Selected = i.Focused = true; i.EnsureVisible(); }
      }
      list.EndUpdate();
      Buttons();
    }
    void Buttons() {
      if (draft == null) return;
      edit.Enabled = list.SelectedItems.Count == 1;
      remove.Enabled = list.SelectedItems.Count > 0;
      save.Enabled = discard.Enabled = unsaved.Visible = Dirty;
    }

    bool Save() {
      try {
        Program.SaveRules(draft);
        engine.Rules = Rules.Parse(draft.ToString());
        var want = (Startup)startup.SelectedIndex;
        bool declined = want != startsNow && !Setup.SetStartup(want);
        startsNow = Setup.Current;
        if (declined) {
          startup.SelectedIndex = (int)startsNow;
          MessageBox.Show(this, "“Start with Windows” was not changed, because that needs administrator approval. Everything else is saved.", Text, MessageBoxButtons.OK, MessageBoxIcon.Information);
        }
      } catch (Exception e) { MessageBox.Show(this, "Could not save: " + e.Message, Text, MessageBoxButtons.OK, MessageBoxIcon.Error); }
      Buttons();
      return !Dirty;
    }
    // False if the user would rather stay.
    bool LeaveChanges() {
      if (!Dirty) return true;
      Open();
      DialogResult r = MessageBox.Show(this, "Save and apply your changes?", Text, MessageBoxButtons.YesNoCancel, MessageBoxIcon.Question);
      if (r == DialogResult.No) Reload();
      return r == DialogResult.No || r == DialogResult.Yes && Save();
    }

    // --- editing ---

    void Edit() {
      if (list.SelectedItems.Count != 1) return;
      var r = (Rules.Rule)list.SelectedItems[0].Tag;
      Ask(r, r.Target, r.Place, r.IsSite);
    }
    void RemoveSelected() {
      foreach (ListViewItem i in list.SelectedItems) draft.All.Remove((Rules.Rule)i.Tag);
      Fill(null);
    }

    void AddProgram(Control under) {
      var menu = new ContextMenuStrip();
      var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase) { self };
      foreach (Process p in Process.GetProcesses())
        using (p) {
          if (p.MainWindowHandle == IntPtr.Zero) continue;
          string path = FocusReader.ProgramPath(p.Id);
          if (path != "" && seen.Add(path)) menu.Items.Add(Path.GetFileName(path) + "   " + Path.GetDirectoryName(path), null, delegate { Ask(null, path, 3, false); });
        }
      menu.Items.Add(new ToolStripSeparator());
      menu.Items.Add("Choose a file…", null, delegate {
        using (var o = new OpenFileDialog { Filter = "Programs|*.exe" }) if (o.ShowDialog(this) == DialogResult.OK) Ask(null, o.FileName, 3, false);
      });
      menu.Show(under, 0, under.Height);
    }

    // Adds a rule, or changes `old`.
    void Ask(Rules.Rule old, string target, byte place, bool site) {
      using (var f = new Dialog(old == null ? "Add" : "Edit", old == null ? "Add" : "OK")) {
        var t = new TextBox { Text = target, Width = 430 };
        var c = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 430 };
        for (int i = 2; i < Rules.PlaceNames.Length; i++) c.Items.Add(Rules.PlaceNames[i]);
        c.SelectedIndex = place - 2;
        f.Add(new Label { Text = site ? "Website address" : "Program", AutoSize = true }); f.Add(t);
        f.Add(new Label { Text = "Place", AutoSize = true, Margin = new Padding(3, 10, 3, 0) }); f.Add(c);
        if (old != null) f.ActiveControl = c;
        string clean = null;
        f.Check = () => {
          string v = t.Text.Trim();
          clean = Rules.Clean(site && !v.Contains("://") ? "https://" + v : v);
          if (clean == null) MessageBox.Show(f, site ? "That is not a valid website address." : "That is not a full program path, such as C:\\Program Files\\App\\App.exe.", f.Text);
          return clean != null;
        };
        if (f.ShowDialog(this) != DialogResult.OK) return;
        if (old != null) draft.All.Remove(old);
        draft.Add((byte)(c.SelectedIndex + 2), clean);
        Fill(clean);
      }
    }

    static Icon Draw(Color c) {
      using (var b = new Bitmap(32, 32)) {
        using (Graphics g = Graphics.FromImage(b)) using (var p = new Pen(c, 3f) { StartCap = LineCap.Round, EndCap = LineCap.Round }) {
          g.SmoothingMode = SmoothingMode.AntiAlias;
          g.DrawArc(p, 3, 3, 26, 26, 150, 240); g.DrawArc(p, 9, 9, 14, 16, 150, 240); g.DrawLine(p, 16, 16, 16, 26);
        }
        return Icon.FromHandle(b.GetHicon());
      }
    }
  }
}

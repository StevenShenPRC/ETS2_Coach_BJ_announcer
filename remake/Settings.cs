using System;
using System.IO;
using System.IO.Compression;
using System.Text.RegularExpressions;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using System.Threading;
using System.Threading.Tasks;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;
using Map = System.Collections.Generic.Dictionary<string,object>;

sealed class BusSettings : Form
{
    const string Page = "https://editor.invalid/editor.html";
    readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    readonly SettingsStore store;
    readonly WebView2 view = new WebView2 { Dock = DockStyle.Fill };
    readonly System.Windows.Forms.Timer poll = new System.Windows.Forms.Timer { Interval = 3000 };
    bool busy, online, dirty, ready;
    int lastRevision;

    BusSettings(int pid)
    {
        store = new SettingsStore(root,pid);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(1180,810);
        MinimumSize = new Size(740,560);
        StartPosition = FormStartPosition.CenterScreen;
        Text = "北京公交 · 报站设置 v" + BuildInfo.Version;
        Controls.Add(view);
        Shown += Start;
        FormClosing += (s,e) => {
            if (dirty && e.CloseReason == CloseReason.UserClosing)
                e.Cancel = MessageBox.Show(this,"有未保存的修改，确定放弃草稿？","关闭设置",
                    MessageBoxButtons.YesNo,MessageBoxIcon.Warning,MessageBoxDefaultButton.Button2) != DialogResult.Yes;
        };
        FormClosed += (s,e) => { poll.Dispose(); view.Dispose(); };
        poll.Tick += (s,e) => { if (!busy && ready) Sync(null,false); };
    }

    static byte[] Preview(string audio, string id) {
        if(!Regex.IsMatch(id, @"\A(?:xiaolijun|xiaoyuan|bj-en)/(?:[A-Za-z0-9_-]+/)*[A-Za-z0-9_.-]+\.wav\z")
           || id.Contains("..") || File.Exists(Path.Combine(audio,id))) return null;
        int split=id.IndexOf('/');
        string path=Path.Combine(audio,id.Substring(0,split)+".bjvoice.zip");
        if(!File.Exists(path)) return null;
        using(var file=File.OpenRead(path))
        using(var archive=new ZipArchive(file,ZipArchiveMode.Read)) {
            var entry=archive.GetEntry("audio/"+Path.ChangeExtension(id.Substring(split+1),".flac"));
            if(entry==null || entry.Length>16*1024*1024 || entry.Length!=entry.CompressedLength) return null;
            var data=new byte[entry.Length];
            using(var stream=entry.Open()) {
                for(int i=0;i<data.Length;) {
                    int n=stream.Read(data,i,data.Length-i);
                    if(n==0) throw new EndOfStreamException();
                    i+=n;
                }
            }
            return data;
        }
    }

    async void Start(object sender,EventArgs args)
    {
        try {
            var env = await CoreWebView2Environment.CreateAsync(null,Path.Combine(root,"EditorProfile"));
            if (view.IsDisposed) return;
            await view.EnsureCoreWebView2Async(env);
            if (view.IsDisposed) return;
            var web = view.CoreWebView2;
            web.SetVirtualHostNameToFolderMapping("editor.invalid",Path.Combine(root,"audio"),CoreWebView2HostResourceAccessKind.Deny);
            web.AddWebResourceRequestedFilter("https://editor.invalid/*.wav",CoreWebView2WebResourceContext.All);
            web.WebResourceRequested += (s,e) => {
                try {
                    var uri=new Uri(e.Request.Uri);
                    if(uri.Host!="editor.invalid") return;
                    var bytes=Preview(Path.Combine(root,"audio"),uri.AbsolutePath.TrimStart('/'));
                    if(bytes!=null) e.Response=env.CreateWebResourceResponse(new MemoryStream(bytes),200,"OK",
                        "Content-Type: audio/flac\r\nCache-Control: no-store");
                } catch(IOException) {} catch(InvalidDataException) {} catch(UnauthorizedAccessException) {}
            };
            web.Settings.AreHostObjectsAllowed = false;
            web.Settings.AreBrowserAcceleratorKeysEnabled = false;
            web.Settings.AreDefaultContextMenusEnabled = false;
            web.NavigationStarting += (s,e) => { e.Cancel = e.Uri != Page || ready; };
            web.NewWindowRequested += (s,e) => { e.Handled = true; };
            web.PermissionRequested += (s,e) => { e.State = CoreWebView2PermissionState.Deny; };
            web.WebMessageReceived += OnMessage;
            web.Navigate(Page);
        } catch (Exception ex) {
            if (!IsDisposed) {
                MessageBox.Show("无法启动设置，请检查 WebView2 运行时。\n" + ex.Message);
                Close();
            }
        }
    }

    void Post(object value)
    {
        if (!view.IsDisposed && view.CoreWebView2 != null && view.CoreWebView2.Source == Page)
            view.CoreWebView2.PostWebMessageAsJson(SettingsStore.Encode(value));
    }

    void OnMessage(object sender,CoreWebView2WebMessageReceivedEventArgs args)
    {
        if (args.Source != Page || view.CoreWebView2.Source != Page) return;
        try {
            var msg = SettingsStore.Decode(args.WebMessageAsJson);
            switch ((string)msg["op"]) {
                case "dirty": dirty = (bool)msg["value"]; break;
                case "reload": Sync(null,true); break;
                case "save": Sync(msg,false); break;
                case "updates": Process.Start(Path.Combine(root,"BeijingBus-Update.exe"),"--manual"); break;
                case "autoUpdate":
                    string opt = Path.Combine(root,"auto-update.off");
                    if ((bool)msg["value"]) File.Delete(opt);
                    else File.WriteAllText(opt,"off");
                    Post(new {op="autoUpdate",value=!File.Exists(opt)});
                    break;
                default: throw new InvalidDataException("未知设置操作。");
            }
        } catch (Exception e) { Post(new {op="error",message=e.Message}); }
    }

    async void Sync(Map save,bool reload)
    {
        if (busy) {
            if (save != null || reload) Post(new {op="error",message="正在同步，请稍后再试。"});
            return;
        }
        busy = true;
        try {
            bool connected = false;
            bool wasOnline = online;
            var patch = save == null ? null : (Map)save["patch"];
            int revision = save == null ? 0 : (int)save["revision"];
            var data = await Task.Run(() => store.Sync(patch,revision,wasOnline && !reload,out connected));
            if (view.IsDisposed) return;
            int current = (int)data["revision"];
            online = connected;
            if (save != null || reload || lastRevision != current || wasOnline != online || !ready) {
                Post(new {op=save != null ? "saved" : reload ? "loaded" : "changed",
                    config=data,online,autoUpdate=!File.Exists(Path.Combine(root,"auto-update.off"))});
            }
            lastRevision = current;
            ready = true;
        } catch (Exception e) {
            lastRevision = 0;
            Post(new {op="error",message=e.Message});
        } finally {
            busy = false;
            if (!view.IsDisposed && !poll.Enabled) {
                ready = true;
                poll.Start();
            }
        }
    }

    [STAThread]
    static int Main(string[] args)
    {
        if (args.Length == 2 && args[0] == "--test-voices") {
            foreach(var id in new[]{"xiaolijun/chime.wav","xiaoyuan/chime.wav","bj-en/beijing-en-arriving.wav"}) {
                var data=Preview(args[1],id);
                if(data==null || data.Length<4 || System.Text.Encoding.ASCII.GetString(data,0,4)!="fLaC") return 2;
            }
            return 0;
        }
        if (args.Length == 1 && args[0] == "--self-test") {
            try { SettingsStore.SelfTest(); return 0; }
            catch (Exception e) { Console.Error.WriteLine(e); return 1; }
        }
        try {
            int pid = 0;
            if (args.Length == 2 && args[0] == "--pid") Int32.TryParse(args[1],out pid);
            Application.EnableVisualStyles();
            bool first;
            using (var wake = new EventWaitHandle(false,EventResetMode.AutoReset,@"Local\BeijingBus-Settings-Activate",out first)) {
                if (!first) { wake.Set(); return 0; }
                using (var form = new BusSettings(pid))
                using (var timer = new System.Windows.Forms.Timer { Interval=350 }) {
                    timer.Tick += (s,e) => {
                        if (!wake.WaitOne(0)) return;
                        if (form.WindowState == FormWindowState.Minimized) form.WindowState = FormWindowState.Normal;
                        form.Show();
                        form.Activate();
                    };
                    timer.Start();
                    Application.Run(form);
                }
            }
            return 0;
        } catch (Exception ex) { MessageBox.Show(ex.Message); return 1; }
    }
}

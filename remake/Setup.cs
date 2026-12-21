using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Reflection;
using System.Collections.Generic;
using System.Windows.Forms;
using Microsoft.Win32;

class Setup {
    static readonly string bin = @"bin\win_x64";
    static bool Valid(string root) {
        return !String.IsNullOrWhiteSpace(root) && File.Exists(Path.Combine(root, bin, "eurotrucks2.exe"));
    }
    static string Locate() {
        foreach (var view in new[]{RegistryView.Registry64, RegistryView.Registry32})
        using (var hive = RegistryKey.OpenBaseKey(RegistryHive.LocalMachine, view))
        using (var key = hive.OpenSubKey(@"SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 227300")) {
            if (key == null) continue;
            string path = key.GetValue("InstallLocation") as string;
            if (Valid(path)) return path;
        }
        return "";
    }
    static void Install(string root, string data, Action<int,int,string> progress=null) {
        if (!Valid(root)) throw new IOException("请选择包含 bin\\win_x64\\eurotrucks2.exe 的游戏根目录。");
        string plugins = Path.Combine(root, bin, "plugins");
        string backup = Path.Combine(data, "backup", Guid.NewGuid().ToString("N"));
        var undo = new Stack<Action>();
        using (var zip = new ZipArchive(Assembly.GetExecutingAssembly().GetManifestResourceStream("payload"))) {
            try {
                int index=0;
                foreach (var item in zip.Entries) {
                    ++index;
                    if(progress!=null && (index%12==1 || index==zip.Entries.Count))
                        progress(index,zip.Entries.Count,item.Name);
                    bool dll = item.FullName.StartsWith("plugins/");
                    string name = item.FullName.Substring(item.FullName.IndexOf('/')+1);
                    if (Path.IsPathRooted(name) || name.Contains("..") || name.Contains(":")) throw new InvalidDataException();
                    string target = Path.Combine(dll ? plugins : data, name);
                    Directory.CreateDirectory(Path.GetDirectoryName(target));
                    if (File.Exists(target)) {
                        if (name == "settings.ini" || name == "vehicle-doors.tsv" || name.EndsWith(".tsv")) continue;
                        string saved = Path.Combine(backup, item.FullName);
                        Directory.CreateDirectory(Path.GetDirectoryName(saved));
                        File.Copy(target, saved);
                        undo.Push(delegate { File.Copy(saved, target, true); });
                    } else undo.Push(delegate { File.Delete(target); });
                    using (var input = item.Open())
                    using (var output = File.Create(target)) input.CopyTo(output);
                }
                File.WriteAllText(Path.Combine(data,"game-root.txt"),root);
            } catch {
                bool failed = false;
                while (undo.Count > 0) try { undo.Pop()(); } catch { failed = true; }
                if (failed) throw new IOException("部分文件未能恢复，请检查备份 " + backup);
                throw;
            }
        }
    }
    static void InstallWithProgress(string root,string data) {
        Exception error=null;
        using(var form=new Form{Text="北京公交报站 v"+BuildInfo.Version,Width=510,Height=156,
                StartPosition=FormStartPosition.CenterScreen,ControlBox=false,FormBorderStyle=FormBorderStyle.FixedDialog}) {
            var label=new Label{Left=22,Top=20,Width=455,Height=25,Text="正在准备安装…"};
            var bar=new ProgressBar{Left=22,Top=56,Width=450,Height=22};
            form.Controls.Add(label);
            form.Controls.Add(bar);
            form.Shown+=async (s,e)=>{
                try {
                    await System.Threading.Tasks.Task.Run(()=>Install(root,data,(i,total,name)=>{
                        form.Invoke(new Action(()=>{
                            bar.Maximum=total; bar.Value=i;
                            label.Text=String.Format("正在复制  {0}/{1}    {2:P0}    {3}",i,total,(double)i/total,name);
                        }));
                    }));
                } catch(Exception ex) {error=ex;}
                finally {form.Close();}
            };
            Application.Run(form);
        }
        if(error!=null) throw error;
    }
    [STAThread]
    static int Main(string[] args) {
        if (args.Length == 1 && args[0] == "--self-test") {
            try {
            string root = Path.Combine(Environment.CurrentDirectory, Guid.NewGuid().ToString("N"));
            Directory.CreateDirectory(Path.Combine(root,bin));
            try {
                File.WriteAllText(Path.Combine(root,bin,"eurotrucks2.exe"),"");
                string data = Path.Combine(root,"data");
                Install(root,data);
                if (!File.ReadAllText(Path.Combine(data,"LICENSE")).Contains("GNU AFFERO GENERAL PUBLIC LICENSE") ||
                    !File.ReadAllText(Path.Combine(data,"THIRD_PARTY_NOTICES.md")).Contains("AGPL-3.0-only")) return 1;
                if(!File.Exists(Path.Combine(data,"BeijingBus-Update.exe")) ||
                   File.ReadAllText(Path.Combine(data,"game-root.txt"))!=root) return 1;
                File.WriteAllText(Path.Combine(data,"settings.ini"),"custom");
                Install(root,data);
                foreach (string file in new[]{
                    "CoachAnnouncer.dll",
                    "scs-telemetry.dll",
                    @"spfPlugins\CoachAnnouncerPanel\CoachAnnouncerPanel.dll"
                })
                    if (new FileInfo(Path.Combine(root,bin,"plugins",file)).Length < 1024) return 1;
                foreach (string lang in new[]{"en.json","zh.json"}) {
                    string loc = Path.Combine(root,bin,"plugins",@"spfPlugins\CoachAnnouncerPanel\localization",lang);
                    if (!File.Exists(loc)) return 1;
                    string text = File.ReadAllText(loc);
                    if (!text.Contains("\"QuickSettings\"") || !text.Contains("\"settings_window\"") || !text.Contains("\"setting\"")) return 1;
                }
                if (File.ReadAllText(Path.Combine(data,"settings.ini")) != "custom") return 1;
                foreach (string item in new[]{"editor.html","editor.js","catalog.js","default.bjp","bj-en/beijing-en-arriving.wav"})
                    if (!File.Exists(Path.Combine(data,"audio",item))) return 1;
                string first = Path.Combine(root,bin,"plugins","CoachAnnouncer.dll");
                File.WriteAllText(first,"previous");
                using (File.Open(Path.Combine(root,bin,"plugins","scs-telemetry.dll"),
                                 FileMode.Open,FileAccess.Read,FileShare.None)) {
                    try { Install(root,data); return 1; }
                    catch (IOException) { return File.ReadAllText(first) == "previous" ? 0 : 1; }
                }
            } finally { Directory.Delete(root,true); }
            } catch (Exception e) { Console.Error.WriteLine(e); return 2; }
        }
        Application.EnableVisualStyles();
        try {
            bool update=args.Length==2 && args[0]=="--update";
            string data=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"CoachAnnouncer");
            var savedPath=Path.Combine(data,"game-root.txt");
            if(update) {
                try {
                    using(var parent=Process.GetProcessById(int.Parse(args[1])))
                        if(parent.ProcessName=="BeijingBus-Update" && !parent.WaitForExit(15000))
                            throw new IOException("请先关闭更新程序。");
                } catch(ArgumentException) {}
            }
            var path = update && File.Exists(savedPath) ? File.ReadAllText(savedPath) : Locate();
            if (!Valid(path)) using (var folder = new FolderBrowserDialog()) {
                folder.Description = "请选择 Euro Truck Simulator 2 根目录";
                if (folder.ShowDialog()!=DialogResult.OK) return 0;
                path = folder.SelectedPath;
            }
            if (!update && MessageBox.Show("将安装北京公交报站和 RenCloud 遥测插件，备份并替换同名 DLL。\n"+path,
                "北京公交报站",MessageBoxButtons.OKCancel)!=DialogResult.OK) return 0;
            if (Process.GetProcessesByName("eurotrucks2").Length>0) throw new IOException("请先退出 ETS2。");
            if(Process.GetProcessesByName("BeijingBus-Settings").Length>0) throw new IOException("请先退出报站设置。");
            InstallWithProgress(path,data);
            if(update) return 0;
            string spfNote = "";
            string spfDll = Path.Combine(path, bin, "plugins", "spf-framework.dll");
            string spfLocDir = Path.Combine(path, bin, "plugins", "spfAssets", "localization");
            if (File.Exists(spfDll) && !Directory.Exists(spfLocDir)) {
                spfNote = "\n\n【提示】检测到已安装 spf-framework.dll，但缺少 spfAssets\\localization 目录，这会导致 SPF 框架界面显示 i18n 键名。请从 SPF Framework 官方完整包补齐 spfAssets 目录。";
            }
            MessageBox.Show("安装完成。启动 ETS2 后允许 SDK 插件，使用小键盘 1、2、3、5 播报。\n已同时安装 SPF 游戏内面板（左 Ctrl + 左 Shift + F8，需已安装 SPF Framework 1.2.6+ 并在插件管理中启用 CoachAnnouncerPanel）。\n独立设置和音频编排请打开 %LOCALAPPDATA%\\CoachAnnouncer\\BeijingBus-Settings.exe。" + spfNote);
            return 0;
        } catch(Exception e) { MessageBox.Show(e.Message,"安装失败"); return 1; }
    }
}

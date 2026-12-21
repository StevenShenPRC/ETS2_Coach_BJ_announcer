using System;
using System.IO;
using Microsoft.Web.WebView2.Core;
using Microsoft.Web.WebView2.WinForms;
using System.Text;
using System.Linq;
using System.Diagnostics;
using System.Windows.Forms;
using System.Drawing;
using System.Collections.Generic;

class BusSettings : Form
{
    readonly string root = AppDomain.CurrentDomain.BaseDirectory;
    readonly Dictionary<string, Func<string>> fields = new Dictionary<string, Func<string>>();
    string ini;
    string[] lines;
    string Read(string key)
    {
        var line = lines.LastOrDefault(x => Key(x) == key);
        return line == null ? "" : line.Substring(line.IndexOf('=') + 1).Trim();
    }
    static string Key(string line)
    {
        return line.Contains("=") ? line.Split('=')[0].Trim().ToLowerInvariant() : "";
    }
    void Choice(int y, string key, string title, string[] options, string[] names)
    {
        Controls.Add(new Label { Left = 24, Top = y + 4, Text = title, AutoSize = true });
        var box = new ComboBox { Left = 152, Top = y, Width = 280, DropDownStyle = ComboBoxStyle.DropDownList };
        box.Items.AddRange(names);
        box.SelectedIndex = Math.Max(0, Array.IndexOf(options, Read(key)));
        Controls.Add(box);
        fields[key] = () => options[box.SelectedIndex];
    }
    void Toggle(int x, string key, string text)
    {
        var box = new CheckBox { Left = x, Top = 210, Text = text, AutoSize = true, Checked = Read(key) == "on" };
        Controls.Add(box);
        fields[key] = () => box.Checked ? "on" : "off";
    }
    static void SavePreset(string target, string text)
    {
        string[] rows = text.TrimEnd('\n').Split('\n');
        string[] keys = { "welcome=", "next=", "approaching=", "finish=" };
        if (text.Length > 262144 || rows.Length != 5 || rows[0] != "BJ-1" ||
            keys.Where((k,i) => !rows[i+1].StartsWith(k, StringComparison.Ordinal)).Any() ||
            text.Contains("..") || text.Contains("\\") || text.Contains('\0'))
            throw new InvalidDataException("预设格式错误");
        string tmp = target + "." + Guid.NewGuid() + ".tmp";
        try {
            File.WriteAllText(tmp, text, new UTF8Encoding(false));
            if (File.Exists(target)) File.Replace(tmp, target, null);
            else File.Move(tmp, target);
        } finally { if (File.Exists(tmp)) File.Delete(tmp); }
    }
    void OpenEditor()
    {
        string audio = Path.Combine(root, "audio");
        string target = Path.Combine(audio, "active.bjp");
        const string page = "https://editor.invalid/editor.html";
        using (var form = new Form { Text = "北京公交 · 音频编排", Width = 1180, Height = 810,
                                     StartPosition = FormStartPosition.CenterParent })
        using (var view = new WebView2 { Dock = DockStyle.Fill }) {
            form.Controls.Add(view);
            form.Shown += async (s,e) => {
                try {
                    var env = await CoreWebView2Environment.CreateAsync(null, Path.Combine(root,"EditorProfile"));
                    if (view.IsDisposed) return;
                    await view.EnsureCoreWebView2Async(env);
                    if (view.IsDisposed) return;
                    var web = view.CoreWebView2;
                    web.SetVirtualHostNameToFolderMapping("editor.invalid", audio, CoreWebView2HostResourceAccessKind.Deny);
                    web.NavigationStarting += (o,a) => { a.Cancel = a.Uri != page; };
                    web.NewWindowRequested += (o,a) => { a.Handled = true; };
                    web.WebMessageReceived += (o,a) => {
                        if (a.Source != page || web.Source != page) return;
                        try {
                            string msg = a.TryGetWebMessageAsString();
                            if (msg == "load") {
                                web.PostWebMessageAsString(File.Exists(target) ? "load:" + File.ReadAllText(target) : "default");
                            } else if (msg.StartsWith("save:", StringComparison.Ordinal)) {
                                SavePreset(target, msg.Substring(5));
                                web.PostWebMessageAsString("saved");
                            }
                        } catch (Exception ex) { web.PostWebMessageAsString("error:" + ex.Message); }
                    };
                    web.Navigate(page);
                } catch (Exception ex) {
                    if (form.IsDisposed) return;
                    MessageBox.Show("内嵌编辑器启动失败，请检查 WebView2 运行时。可用浏览器打开 audio\\editor.html。\n" + ex.Message);
                    form.Close();
                }
            };
            form.ShowDialog(this);
        }
    }
    BusSettings()
    {
        ini = Path.Combine(root, "settings.ini");
        lines = File.ReadAllLines(ini);
        Font = new Font("Microsoft YaHei UI", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(466, 510);
        StartPosition = FormStartPosition.CenterScreen;
        Text = "北京公交报站设置 v" + BuildInfo.Version;
        Choice(20, "voice_pack", "播报音色", new[] { "xiaolijun", "xiaoyuan" }, new[] { "肖丽君", "小媛" });
        Choice(68, "door_mode", "车门数量", new[] { "auto", "2", "3", "4" }, new[] { "自动识别车型", "双门", "三门", "四门" });
        Choice(116, "ticket_mode", "售票类型", new[] { "auto", "normal", "semi" }, new[] { "跟随门数（双门无人，三四门准无人）", "无人售票车", "准无人售票车" });
        Controls.Add(new Label { Left = 24, Top = 173, Text = "站名后缀（需导入新版纯站名包）", AutoSize = true });
        Toggle(24, "suffix_line", "公交场站");
        Toggle(178, "suffix_tourist", "景区站");
        Toggle(318, "suffix_viewpoint", "观景台");
        Controls.Add(new Label { Left = 24, Top = 257, Text = "保存设置后请重启游戏。音频编排在下次播报生效。", AutoSize = true });
        Controls.Add(new Label { Left=24, Top=302, Text="线路号", AutoSize=true });
        var route = new ComboBox { Left=110, Top=298, Width=322, Text=Read("route_number") };
        route.Items.AddRange(new object[] { "快速公交1线车", "快速公交2线车", "快速公交3线车", "快速公交4线车",
            "全国工人先锋号线路", "工人先锋号线路", "青年文明号线路", "全国青年文明号线路", "敬老爱老示范线路", "全国敬老文明号线路" });
        Controls.Add(route);
        Controls.Add(new Label { Left=24, Top=341, Text="可直接输入线路号，选择荣誉前缀后请补上线路号。", AutoSize=true });
        fields["route_number"] = () => {
            string value = route.Text.Trim();
            if (Encoding.UTF8.GetByteCount(value)>63 || value.Any(c => Char.IsControl(c) || c=='#' || c==';')
                || value.EndsWith("线路")) throw new InvalidDataException("请补全线路号，限 63 字节，不含 # 或分号。");
            return value;
        };
        var edit = new Button { Text = "打开音频编排页面", Left = 24, Top = 390, Width = 195, Height = 46 };
        edit.Click += (sender, e) => { try { OpenEditor(); } catch (Exception ex) { MessageBox.Show(ex.Message); } };
        Controls.Add(edit);
        var save = new Button { Text = "保存设置", Left = 278, Top = 390, Width = 154, Height = 46 };
        save.Click += (sender, e) =>
        {
            try
            {
                var result = File.ReadAllLines(ini).Where(l => !fields.ContainsKey(Key(l))).ToList();
                foreach (var f in fields) result.Add(f.Key + "=" + f.Value());
                var temp = ini + "." + Guid.NewGuid() + ".tmp";
                File.WriteAllLines(temp, result, new UTF8Encoding(false));
                File.Replace(temp, ini, null);
                MessageBox.Show("设置已保存，重启游戏后生效。");
            }
            catch (Exception ex) { MessageBox.Show(ex.Message); }
        };
        Controls.Add(save);
        var opt = Path.Combine(root,"auto-update.off");
        var auto = new CheckBox { Left=24, Top=453, AutoSize=true, Text="启动游戏时自动更新正式版", Checked=!File.Exists(opt) };
        auto.CheckedChanged += (sender,e) => {
            try { if (auto.Checked) File.Delete(opt); else File.WriteAllText(opt,"off"); }
            catch (Exception ex) { MessageBox.Show(ex.Message); }
        };
        var check = new Button { Text="检查更新", Left=278, Top=447, Width=154, Height=36 };
        check.Click += (sender,e) => {
            try { Process.Start(Path.Combine(root,"BeijingBus-Update.exe"),"--manual"); }
            catch (Exception ex) { MessageBox.Show(ex.Message); }
        };
        Controls.Add(auto);
        Controls.Add(check);
    }
    [STAThread]
    static void Main()
    {
        Application.EnableVisualStyles();
        try { Application.Run(new BusSettings()); } catch (Exception ex) { MessageBox.Show(ex.Message); }
    }
}

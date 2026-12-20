using System;
using System.IO;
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
    BusSettings()
    {
        ini = Path.Combine(root, "settings.ini");
        lines = File.ReadAllLines(ini);
        Font = new Font("Microsoft YaHei UI", 10);
        AutoScaleMode = AutoScaleMode.Dpi;
        ClientSize = new Size(466, 380);
        StartPosition = FormStartPosition.CenterScreen;
        Text = "北京公交报站设置";
        Choice(20, "voice_pack", "播报音色", new[] { "xiaolijun", "xiaoyuan" }, new[] { "肖丽君", "小媛" });
        Choice(68, "door_mode", "车门数量", new[] { "auto", "2", "3", "4" }, new[] { "自动识别车型", "双门", "三门", "四门" });
        Choice(116, "ticket_mode", "售票类型", new[] { "auto", "normal", "semi" }, new[] { "跟随门数（双门无人，三四门准无人）", "无人售票车", "准无人售票车" });
        Controls.Add(new Label { Left = 24, Top = 173, Text = "站名后缀（需导入新版纯站名包）", AutoSize = true });
        Toggle(24, "suffix_line", "公交场站");
        Toggle(178, "suffix_tourist", "景区站");
        Toggle(318, "suffix_viewpoint", "观景台");
        Controls.Add(new Label { Left = 24, Top = 257, Text = "保存设置后请重启游戏。音频编排在下次播报生效。", AutoSize = true });
        var edit = new Button { Text = "打开音频编排页面", Left = 24, Top = 302, Width = 195, Height = 46 };
        edit.Click += (sender, e) => { try { Process.Start(Path.Combine(root, @"audio\editor.html")); } catch (Exception ex) { MessageBox.Show(ex.Message); } };
        Controls.Add(edit);
        var save = new Button { Text = "保存设置", Left = 278, Top = 302, Width = 154, Height = 46 };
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
    }
    [STAThread]
    static void Main()
    {
        Application.EnableVisualStyles();
        try { Application.Run(new BusSettings()); } catch (Exception ex) { MessageBox.Show(ex.Message); }
    }
}

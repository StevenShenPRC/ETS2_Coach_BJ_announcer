using System;
using System.IO;
using System.IO.Pipes;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using System.Diagnostics;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.ComponentModel;
using System.Threading;
using System.Web.Script.Serialization;
using Microsoft.Win32.SafeHandles;
using Map = System.Collections.Generic.Dictionary<string,object>;

// WebView never supplies a path, pipe name, executable name or target process.
sealed class SettingsStore
{
    const int Limit = 1024 * 1024;
    readonly string root, path;
    readonly int preferredPid;
    static readonly UTF8Encoding Utf8 = new UTF8Encoding(false, true);
    static readonly string[] Hotkeys = { "welcome", "next", "approaching", "finish" };
    static readonly Map Defaults = new Map {
        {"voice_pack","xiaolijun"}, {"route_number",""}, {"volume",65}, {"auto_approach_m",1000},
        {"door_mode","auto"}, {"ticket_mode","auto"}, {"slogan_mode","alternate"},
        {"auto_next",true}, {"auto_finish",true}, {"suffix_line",false}, {"suffix_tourist",false},
        {"suffix_viewpoint",false}, {"welcome","Num1"}, {"next","Num2"}, {"approaching","Num3"},
        {"finish","Num5"}, {"preset",""}, {"metadata",new Map()}
    };
    internal static string Encode(object value) { return new JavaScriptSerializer().Serialize(value); }
    internal static Map Decode(string text)
    {
        if (Utf8.GetByteCount(text) > Limit) throw new InvalidDataException("数据超过 1 MiB。");
        var data = new JavaScriptSerializer().DeserializeObject(text) as Map;
        if (data == null) throw new InvalidDataException("配置必须为 JSON 对象。");
        return data;
    }
    internal SettingsStore(string directory, int pid)
    {
        root = directory;
        path = Path.Combine(root, "settings.json");
        preferredPid = pid;
    }
    static void Require(bool condition, string key)
    {
        if (!condition) throw new InvalidDataException("配置无效，请检查 " + key);
    }
    static void ValidatePreset(string value)
    {
        if (value.Length == 0) return;
        string[] rows = value.Replace("\r\n", "\n").TrimEnd('\n').Split('\n');
        Require(Utf8.GetByteCount(value) <= 262144 && rows.Length == 5 && rows[0] == "BJ-1", "preset");
        for (int i = 0; i < 4; ++i) {
            string prefix = Hotkeys[i] + "=";
            Require(rows[i+1].StartsWith(prefix, StringComparison.Ordinal), prefix);
            foreach (var token in rows[i+1].Substring(prefix.Length).Split(new[]{' ','\t'}, StringSplitOptions.RemoveEmptyEntries)) {
                string[] parts = token.Split(':');
                int gap;
                Require(parts.Length == 2 && Int32.TryParse(parts[0], out gap) && gap >= 0 && gap <= 60000 &&
                    Regex.IsMatch(parts[1], @"^@?[a-zA-Z0-9_-]+(?:/[a-zA-Z0-9_-]+)*\z"), "preset");
            }
        }
    }
    static void Validate(Map data)
    {
        Require(data.ContainsKey("schema") && Object.Equals(data["schema"],2), "schema");
        Require(data.ContainsKey("revision") && data["revision"] is int && (int)data["revision"] >= 1, "revision");
        foreach (var field in Defaults) {
            if (field.Key == "metadata" && !data.ContainsKey(field.Key)) data.Add(field.Key,new Map());
            Require(data.ContainsKey(field.Key),field.Key);
            Require(data[field.Key] != null && data[field.Key].GetType() == field.Value.GetType(),field.Key);
        }
        Require(new[]{"xiaolijun","xiaoyuan"}.Contains(data["voice_pack"]), "voice_pack");
        Require(new[]{"auto","2","3","4"}.Contains(data["door_mode"]), "door_mode");
        Require(new[]{"auto","normal","semi"}.Contains(data["ticket_mode"]), "ticket_mode");
        Require(new[]{"off","alternate","every_stop"}.Contains(data["slogan_mode"]), "slogan_mode");
        string route = (string)data["route_number"];
        Require(route == route.Trim() && Utf8.GetByteCount(route) <= 63 &&
            !route.Any(c => Char.IsControl(c) || c == ';' || c == '#'),"route_number");
        int volume = (int)data["volume"], distance = (int)data["auto_approach_m"];
        Require(volume >= 0 && volume <= 100, "volume");
        Require(distance == 0 || (distance >= 300 && distance <= 25000), "auto_approach_m");
        var used = new HashSet<string>();
        foreach (var k in Hotkeys) {
            string[] parts = ((string)data[k]).ToUpperInvariant().Split('+').Select(x => x.Trim()).ToArray();
            if (parts.Length == 1 && parts[0] == "OFF") continue;
            var mods = parts.Take(parts.Length - 1).OrderBy(x => x).ToArray();
            Require(Regex.IsMatch(parts.Last(), @"^([A-Z0-9]|F([1-9]|1[0-9]|2[0-4])|NUM[0-9]|END|HOME|INSERT|PAGEUP|PAGEDOWN)\z") &&
                mods.All(x => x=="CTRL" || x=="SHIFT" || x=="ALT") && mods.Distinct().Count() == mods.Length &&
                used.Add(String.Join("+",mods) + ":" + parts.Last()), k);
        }
        ValidatePreset((string)data["preset"]);
        foreach (var label in (Map)data["metadata"])
            Require(label.Key.Length <= 512 && label.Value is string && ((string)label.Value).Length <= 1024,"metadata");
        Require(Utf8.GetByteCount(Encode(data)) <= 900 * 1024, "settings.json 超出大小限制");
    }
    static string ReadText(string file, int max)
    {
        Require(new FileInfo(file).Length <= max, Path.GetFileName(file));
        return File.ReadAllText(file, Utf8);
    }
    Map Load()
    {
        if (File.Exists(path)) {
            var current = Decode(ReadText(path,900 * 1024));
            Validate(current);
            return current;
        }
        var config = new Map(Defaults) { {"schema",2}, {"revision",1} };
        var legacy = new Map();
        string ini = Path.Combine(root,"settings.ini"), bjp = Path.Combine(root,"audio","active.bjp");
        if (File.Exists(ini)) {
            foreach (string line in ReadText(ini,8192).Split('\n')) {
                var pair = line.Split('#',';')[0].Split(new[]{'='},2);
                if (pair.Length != 2) continue;
                string key = pair[0].Trim().ToLowerInvariant(), value = pair[1].Trim();
                if (!Defaults.ContainsKey(key) || key == "preset" || key == "metadata") {
                    legacy[pair[0].Trim()] = value;
                    continue;
                }
                if (key == "voice_pack" && value == "original") value = "xiaolijun";
                if (Defaults.ContainsKey(key) && Defaults[key] is bool) {
                    Require(value == "on" || value == "off",key);
                    config[key] = value == "on";
                } else if (Defaults.ContainsKey(key) && Defaults[key] is int) config[key] = Int32.Parse(value);
                else config[key] = value;
            }
        }
        if (legacy.Count != 0) config["legacy"] = legacy;
        if (File.Exists(bjp)) config["preset"] = ReadText(bjp,262144);
        Validate(config);
        foreach (string file in new[]{ini,bjp})
            if (File.Exists(file) && !File.Exists(file+".bak")) File.Copy(file,file+".bak");
        Write(config);
        return config;
    }
    void Write(Map data)
    {
        string temp = path + "." + Guid.NewGuid() + ".tmp";
        try {
            var bytes = Utf8.GetBytes(Encode(data));
            using (var output = new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None)) {
                output.Write(bytes,0,bytes.Length);
                output.Flush(true);
            }
            if (File.Exists(path)) File.Replace(temp,path,null);
            else File.Move(temp,path);
        } finally { if (File.Exists(temp)) File.Delete(temp); }
    }
    static Map Apply(Map current, Map patch)
    {
        var next = new Map(current);
        foreach (var field in patch) {
            Require(Defaults.ContainsKey(field.Key),field.Key);
            next[field.Key] = field.Value;
        }
        Validate(next);
        return next;
    }
    Map Offline(Map patch,int revision)
    {
        using (var guard = new FileStream(Path.Combine(root,"settings.lock"),FileMode.OpenOrCreate,FileAccess.ReadWrite,FileShare.None)) {
            var current = Load();
            if (patch == null) return current;
            if ((int)current["revision"] != revision) throw new InvalidOperationException("配置已变化。请重新载入后再编辑。");
            var next = Apply(current,patch);
            next["revision"] = checked(revision+1);
            Validate(next);
            Write(next);
            return next;
        }
    }
    [DllImport("kernel32.dll",SetLastError=true)]
    static extern bool GetNamedPipeServerProcessId(SafePipeHandle pipe,out uint serverPid);
    [DllImport("kernel32.dll",SetLastError=true,CharSet=CharSet.Unicode,ExactSpelling=true)]
    static extern SafePipeHandle CreateFileW(string path,uint access,uint share,IntPtr security,
        uint disposition,uint flags,IntPtr template);
    static NamedPipeClientStream Connect(int pid)
    {
        const uint Overlapped=0x40000000, SqosPresent=0x100000, Identification=0x10000;
        const uint ReadWrite=0xc0000000, OpenExisting=3;
        var elapsed = Stopwatch.StartNew();
        while (true) {
            SafePipeHandle handle = CreateFileW(@"\\.\pipe\BeijingBus-Settings-"+pid,ReadWrite,0,
                IntPtr.Zero,OpenExisting,Overlapped|SqosPresent|Identification,IntPtr.Zero);
            if (!handle.IsInvalid) {
                try { return new NamedPipeClientStream(PipeDirection.InOut,true,true,handle); }
                catch { handle.Dispose(); throw; }
            }
            int code = Marshal.GetLastWin32Error();
            handle.Dispose();
            if (code == 2 || code == 3) return null;
            if (code != 231 || elapsed.ElapsedMilliseconds >= 300) throw new Win32Exception(code);
            Thread.Sleep(15);
        }
    }
    static byte[] ReadBytes(Stream stream, int count)
    {
        Require(count > 0 && count <= Limit, "消息长度");
        byte[] data = new byte[count];
        for (int done=0;done<count;) {
            int n=stream.Read(data,done,count-done);
            if (n==0) throw new EndOfStreamException("与游戏的连接已断开。");
            done+=n;
        }
        return data;
    }
    static Map Request(Stream stream, object request)
    {
        byte[] bytes = Utf8.GetBytes(Encode(request));
        Require(bytes.Length <= Limit, "消息长度");
        stream.Write(BitConverter.GetBytes(bytes.Length),0,4);
        stream.Write(bytes,0,bytes.Length);
        var reply = Decode(Utf8.GetString(ReadBytes(stream,BitConverter.ToInt32(ReadBytes(stream,4),0))));
        Require(Object.Equals(reply["protocol"],1), "协议版本，请更新插件和设置程序。");
        if (!Object.Equals(reply["ok"],true)) {
            string code = (string)reply["error"];
            throw new InvalidOperationException(code == "conflict" ? "游戏配置已变化。请重新载入后再编辑。" : "游戏拒绝请求 · "+code);
        }
        return reply;
    }
    internal Map Sync(Map patch, int revision, bool onlineOnly, out bool online)
    {
        int[] pids = Process.GetProcessesByName("eurotrucks2").Select(p => {
            using (p) return p.Id;
        }).OrderByDescending(id => id == preferredPid).ToArray();
        return SyncPids(patch,revision,onlineOnly,out online,pids);
    }
    internal Map SyncPids(Map patch, int revision, bool onlineOnly, out bool online, int[] pids)
    {
        online = false;
        foreach (int pid in pids) {
            using (var stream = Connect(pid)) {
                if (stream == null) continue;
                uint serverPid;
                Require(GetNamedPipeServerProcessId(stream.SafePipeHandle,out serverPid) && serverPid == pid,"游戏进程");
                using (var timeout = new Timer(_ => stream.Dispose(),null,4000,Timeout.Infinite)) {
                    Request(stream,new {op="hello",protocol=1});
                    Map data = (Map)Request(stream,new {op="config.get",revision})["config"];
                    Validate(data);
                    if (patch != null) {
                        if ((int)data["revision"] != revision) throw new InvalidOperationException("配置已变化。请重新载入后再编辑。");
                        Apply(data,patch);
                        Request(stream,new {op="config.patch",revision,patch});
                        data = (Map)Request(stream,new {op="config.save",revision})["config"];
                        Validate(data);
                    }
                    online = true;
                    return data;
                }
            }
        }
        if (onlineOnly) throw new IOException("游戏连接已断开，草稿已保留。可等待重连或重新载入离线配置。");
        return Offline(patch,revision);
    }
    internal static void SelfTest()
    {
        string dir = Path.Combine(Path.GetTempPath(),"BJSettings-"+Guid.NewGuid());
        Directory.CreateDirectory(Path.Combine(dir,"audio"));
        try {
            var store = new SettingsStore(dir,0);
            File.WriteAllText(Path.Combine(dir,"settings.ini"),"extra=keep\nvolume=30\nsuffix_line=on\nroute_number=专73路\n",Utf8);
            File.WriteAllText(Path.Combine(dir,"audio","active.bjp"),"BJ-1\nwelcome=0:@route\nnext=\napproaching=\nfinish=\n",Utf8);
            var a = store.Offline(null,0);
            Require((int)a["volume"]==30 && (bool)a["suffix_line"] && (string)a["preset"]!="" &&
                File.Exists(Path.Combine(dir,"audio","active.bjp.bak")), "migration");
            store.Offline(new Map{{"volume",50}},1);
            var b = store.Offline(null,0);
            Require((int)b["revision"]==2 && (int)b["volume"]==50 && (string)((Map)b["legacy"])["extra"]=="keep","save");
            try { store.Offline(new Map(),1); throw new Exception("conflict missed"); } catch (InvalidOperationException) {}
            try { store.Offline(new Map{{"volume",999}},2); throw new Exception("validation missed"); } catch (InvalidDataException) {}
            using (var stream = File.Open(Path.Combine(dir,"settings.lock"),FileMode.Open,FileAccess.ReadWrite,FileShare.None)) {
                try { store.Offline(new Map(),2); throw new Exception("lock missed"); } catch (IOException) {}
            }
            Require(Encode(store.Offline(null,0))==Encode(b),"failed write changed settings");
            File.WriteAllText(store.path,"{!");
            try { store.Offline(null,0); throw new Exception("corrupt json accepted"); } catch (ArgumentException) {}
            Require(File.ReadAllText(store.path)=="{!", "corrupt json overwritten");
        } finally { Directory.Delete(dir,true); }
    }
}

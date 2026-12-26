using System;
using System.IO;
using System.IO.Compression;
using System.Diagnostics;
using System.Reflection;
using System.Collections.Generic;
using System.Linq;
using System.Security.Cryptography;
using System.Web.Script.Serialization;
using System.Windows.Forms;
using Microsoft.Win32;

class Setup {
    const string bin = @"bin\win_x64";
    const string Manifest = "install-manifest.json";
    const string Maintenance = "BeijingBus-Maintenance.exe";
    const string Registration = @"Software\Microsoft\Windows\CurrentVersion\Uninstall\BeijingBusCoachAnnouncer";
    const string Title = "北京公交报站";
    const string Spf = "plugins/spf-framework.dll";
    const string Telemetry = "plugins/scs-telemetry.dll";
    static readonly StringComparer CI = StringComparer.OrdinalIgnoreCase;
    static readonly JavaScriptSerializer Json = new JavaScriptSerializer { MaxJsonLength=8388608 };

    public class Record {
        public string Root, Version;
        public Dictionary<string,string> Files = new Dictionary<string,string>(CI);
    }

    static bool Valid(string root) {
        return !String.IsNullOrWhiteSpace(root) && CI.Equals(Path.GetFullPath(root),root)
            && File.Exists(Path.Combine(root, bin, "eurotrucks2.exe"));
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
    static string Hash(Stream input) {
        using (var sha=SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(input)).Replace("-","");
    }
    static string Digest(string path) {
        if (!File.Exists(path)) return null;
        using(var stream=File.OpenRead(path)) return Hash(stream);
    }
    static void NoLinks(string path) {
        for (string p=path; p!=null; p=Path.GetDirectoryName(p)) {
            try {
                if ((File.GetAttributes(p) & FileAttributes.ReparsePoint)!=0)
                    throw new InvalidDataException("拒绝链接路径 " + p);
            } catch(FileNotFoundException) {} catch(DirectoryNotFoundException) {}
        }
    }
    static string Child(string root,string name) {
        foreach (var part in name.Split('/'))
            if (part.Length==0 || part.EndsWith(".") || part.EndsWith(" ") ||
                part.IndexOfAny(Path.GetInvalidFileNameChars())>=0)
                throw new InvalidDataException("无效安装路径 " + name);
        string path=Path.GetFullPath(Path.Combine(root,name.Replace('/','\\')));
        if(!path.StartsWith(Path.GetFullPath(root).TrimEnd('\\')+"\\", StringComparison.OrdinalIgnoreCase))
            throw new InvalidDataException(name);
        NoLinks(path);
        return path;
    }
    static string Target(string root,string data,string key) {
        if(key.StartsWith("data/",StringComparison.Ordinal)) return Child(data,key.Substring(5));
        if(key=="desktop" || key=="menu")
            return Child(Environment.GetFolderPath(key=="desktop" ? Environment.SpecialFolder.DesktopDirectory :
                Environment.SpecialFolder.Programs), "北京公交报站设置.lnk");
        if(key==Spf || key==Telemetry || key=="plugins/CoachAnnouncer.dll" ||
            key.StartsWith("plugins/spfAssets/",StringComparison.Ordinal) ||
            key.StartsWith("plugins/spfPlugins/CoachAnnouncerPanel/",StringComparison.Ordinal))
            return Child(Path.Combine(root,bin),key);
        throw new InvalidDataException("未识别的安装项 " + key);
    }
    static Record Read(string root,string data) {
        string path=Child(data,Manifest);
        if(!File.Exists(path)) return new Record {Root=root};
        var r=Json.Deserialize<Record>(File.ReadAllText(path));
        if(r==null || !CI.Equals(r.Root,root) || r.Files==null || String.IsNullOrEmpty(r.Version))
            throw new InvalidDataException("游戏路径与安装清单不符或清单损坏。请先恢复原清单。");
        r.Files=new Dictionary<string,string>(r.Files,CI);
        foreach(var pair in r.Files) {
            Target(root,data,pair.Key);
            if(pair.Key=="data/"+Manifest || pair.Value==null || pair.Value.Length!=64 || !pair.Value.All(Uri.IsHexDigit))
                throw new InvalidDataException("安装清单损坏。");
        }
        return r;
    }

    // Stage writes beside the destination so promotion and rollback never cross volumes.
    sealed class Changes : IDisposable {
        readonly Stack<Action> undo=new Stack<Action>();
        readonly List<string> temporary=new List<string>();
        readonly string id=Guid.NewGuid().ToString("N");
        readonly string data;
        public Changes(string folder) { data=folder; }
        public void Replace(string path,string expected,Action<string> write,string backupKey=null) {
            NoLinks(path);
            Directory.CreateDirectory(Path.GetDirectoryName(path));
            string prefix=Path.Combine(Path.GetDirectoryName(path),Guid.NewGuid().ToString("N"));
            string stage=prefix+".new", old=prefix+".old";
            if(write!=null) {
                if(File.Exists(stage)) throw new IOException(stage);
                temporary.Add(stage);
                write(stage);
            }
            if(Digest(path)!=expected) throw new IOException("文件已变动，请重新检查 " + path);
            if(expected!=null) {
                if(backupKey!=null) {
                    string backup=Child(data,"backup/"+id+"/"+backupKey);
                    Directory.CreateDirectory(Path.GetDirectoryName(backup));
                    File.Copy(path,backup);
                }
                File.Move(path,old);
                temporary.Add(old);
                undo.Push(()=>File.Move(old,path));
            }
            if(write!=null) {
                File.Move(stage,path);
                undo.Push(()=>File.Delete(path));
            }
        }
        public void Commit() { undo.Clear(); }
        public void Dispose() {
            var errors=new List<string>();
            while(undo.Count>0) try { undo.Pop()(); } catch(Exception e) { errors.Add(e.Message); }
            if(errors.Count!=0) throw new IOException("部分文件未恢复，请保留 .old 文件。\n"+String.Join("\n",errors));
            foreach(string p in temporary) try { File.Delete(p); } catch(IOException) { } catch(UnauthorizedAccessException) { }
        }
    }
    static void VerifyRegistration(string data) {
        using(var key=Registry.CurrentUser.OpenSubKey(Registration)) {
            if(key==null) return;
            string expected=key.GetValue("ManifestSHA256") as string;
            if(expected!=null && expected!=Digest(Child(data,Manifest)))
                throw new InvalidDataException("安装清单缺失或被修改。请恢复原清单后再操作。");
        }
    }
    static void Register(string data) {
        var values=new Dictionary<string,object> {
            {"DisplayName",Title},{"DisplayVersion",BuildInfo.Version},{"InstallLocation",data},
            {"DisplayIcon",Child(data,"BeijingBus-Settings.exe")},
            {"UninstallString","\""+Child(data,Maintenance)+"\" --uninstall"},
            {"ManifestSHA256",Digest(Child(data,Manifest))},{"NoModify",1},{"NoRepair",1}
        };
        bool existed;
        using(var previous=Registry.CurrentUser.OpenSubKey(Registration)) existed=previous!=null;
        try {
            using(var key=Registry.CurrentUser.CreateSubKey(Registration)) {
                var old=values.Keys.ToDictionary(k=>k,k=>key.GetValue(k));
                try { foreach(var entry in values) key.SetValue(entry.Key,entry.Value); }
                catch {
                    if(existed) foreach(var entry in old)
                        if(entry.Value==null) key.DeleteValue(entry.Key,false);
                        else key.SetValue(entry.Key,entry.Value);
                    throw;
                }
            }
        } catch {
            if(!existed) Registry.CurrentUser.DeleteSubKey(Registration,false);
            throw;
        }
    }
    static void Shortcut(Changes tx,Record r,string data,string key,List<string> notes) {
        var path=Target(r.Root,data,key);
        var hash=Digest(path);
        string known;
        if(hash!=null && (!r.Files.TryGetValue(key,out known) || known!=hash)) {
            notes.Add("保留已有快捷方式 "+path);
            return;
        }
        tx.Replace(path,hash,tmp=>{
            var shell=Activator.CreateInstance(Type.GetTypeFromProgID("WScript.Shell",true));
            dynamic link=((dynamic)shell).CreateShortcut(tmp+".lnk");
            try {
                link.TargetPath=Child(data,"BeijingBus-Settings.exe");
                link.WorkingDirectory=data;
                link.Save();
                File.Move(tmp+".lnk",tmp);
            } finally { File.Delete(tmp+".lnk"); }
        });
        r.Files[key]=Digest(path);
    }
    static bool IsAsset(string key) { return key.StartsWith("plugins/spfAssets/",StringComparison.Ordinal); }
    static bool Ends(string key,string ext) { return key.EndsWith(ext,StringComparison.OrdinalIgnoreCase); }
    static bool Config(string key) {
        return key=="data/settings.ini" || key=="data/settings.json" || key=="data/auto-update.off" || Ends(key,".tsv");
    }
    static bool MayUpgrade(string dll,Func<string,bool> confirm,List<string> notes) {
        var info=FileVersionInfo.GetVersionInfo(dll);
        var existing=new Version(info.FileMajorPart,info.FileMinorPart,info.FileBuildPart,info.FilePrivatePart);
        if(existing.Major>0 && existing<new Version(BuildInfo.SpfVersion+".0") && confirm!=null &&
            confirm("现有 SPF "+existing+" 可能供其他 MOD 共用。是否备份并升级至 "+BuildInfo.SpfVersion+"？")) return true;
        notes.Add("已保留现有 SPF 和资源，版本较新、无法确认或未授权升级。请检查面板兼容性。");
        return false;
    }
    static void Install(string root,string data,List<string> notes,bool system=false,bool desktop=false,bool menu=false,
        Action<int,int,string> progress=null,Func<string,bool> confirm=null) {
        if(!Valid(root)) throw new IOException("请选择包含 bin\\win_x64\\eurotrucks2.exe 的游戏根目录。");
        var r=Read(root,data);
        var seen=new HashSet<string>(CI);
        using(var zip=new ZipArchive(Assembly.GetExecutingAssembly().GetManifestResourceStream("payload")))
        using(var tx=new Changes(data)) {
            string framework=Target(root,data,Spf);
            string current=Digest(framework);
            bool skipFramework=false,fillOnly=false;
            if(current!=null && zip.GetEntry(Spf)!=null) {
                using(var input=zip.GetEntry(Spf).Open()) fillOnly=current==Hash(input);
                if(!fillOnly) skipFramework=!MayUpgrade(framework,confirm,notes);
            }
            int index=0;
            foreach(var item in zip.Entries) {
                if(!seen.Add(item.FullName)) throw new InvalidDataException(item.FullName);
                ++index;
                if(progress!=null && (index%12==1 || index==zip.Entries.Count))
                    progress(index,zip.Entries.Count,item.Name);
                string key=item.FullName, path=Target(root,data,key);
                if((key==Spf || IsAsset(key)) && skipFramework) continue;
                string before=Digest(path),known,after;
                bool managed=r.Files.TryGetValue(key,out known) && before==known;
                using(var input=item.Open()) after=Hash(input);
                if(before==after) {
                    // A pre-existing shared file remains unowned even if byte-identical.
                    if(key!=Telemetry && key!=Spf && !IsAsset(key)) r.Files[key]=after;
                    continue;
                }
                if(before!=null) {
                    if(IsAsset(key) && fillOnly) continue;
                    if(Config(key) || (!managed && (Ends(key,".bjvoice.zip") || Ends(key,".wav") || Ends(key,".bjp") || key==Telemetry))) {
                        notes.Add("保留 "+path);
                        continue;
                    }
                }
                tx.Replace(path,before,tmp=>{
                    using(var input=item.Open())
                    using(var output=File.Open(tmp,FileMode.CreateNew,FileAccess.Write)) input.CopyTo(output);
                    if(Digest(tmp)!=after) throw new InvalidDataException("校验失败 "+key);
                },key);
                r.Files[key]=after;
            }
            foreach(string required in new[]{"data/"+Maintenance,"data/BeijingBus-Settings.exe","plugins/CoachAnnouncer.dll"})
                if(!seen.Contains(required)) throw new InvalidDataException("安装包缺少 "+required);
            foreach(string key in r.Files.Keys.ToArray()) {
                if(seen.Contains(key) || key=="desktop" || key=="menu" || key=="data/game-root.txt" ||
                    Classify(key,true)!=Core) continue;
                string stale=Target(root,data,key);
                if(Digest(stale)==r.Files[key]) {
                    tx.Replace(stale,r.Files[key],null,key);
                    r.Files.Remove(key);
                }
            }
            var saved=Child(data,"game-root.txt");
            if(!File.Exists(saved) || File.ReadAllText(saved)!=root)
                tx.Replace(saved,Digest(saved),tmp=>File.WriteAllText(tmp,root),"data/game-root.txt");
            r.Files["data/game-root.txt"]=Digest(saved);
            if(system && desktop) Shortcut(tx,r,data,"desktop",notes);
            if(system && menu) Shortcut(tx,r,data,"menu",notes);
            r.Version=BuildInfo.Version;
            var manifest=Child(data,Manifest);
            tx.Replace(manifest,Digest(manifest),tmp=>File.WriteAllText(tmp,Json.Serialize(r)));
            if(system) Register(data);
            tx.Commit();
        }
    }

    const string Core="程序、快捷方式及原版音频", Changed="⚠ 修改过的音频", Custom="自定义音频";
    const string Sdk="⚠ 共享 SDK · ";
    static string Classify(string key,bool unchanged) {
        if(key==Telemetry) return Sdk+"遥测 DLL";
        if(key==Spf) return Sdk+"SPF 框架";
        if(IsAsset(key)) return Sdk+"SPF 资源";
        if(key.StartsWith("data/backup/") || Ends(key,".bak")) return "历史备份";
        if(Config(key)) return "配置及站点表";
        if(Ends(key,".bjp")) return "预设";
        if(Ends(key,".bjvoice.zip")) return unchanged ? Core : Changed;
        if(Ends(key,".wav") && !unchanged) return Changed;
        if(!unchanged) return "单独确认 · "+key;
        return Core;
    }
    class Removal {
        public string Path,Group,Hash,Key;
        public long Bytes;
        public bool Remove;
    }
    static IEnumerable<string> Walk(string path) {
        NoLinks(path);
        foreach(string f in Directory.EnumerateFileSystemEntries(path)) {
            if((File.GetAttributes(f)&FileAttributes.ReparsePoint)!=0) continue;
            if(Directory.Exists(f)) {
                foreach(string file in Walk(f)) yield return file;
            } else yield return f;
        }
    }
    static List<Removal> Inventory(string root,string data) {
        var r=Read(root,data);
        if(r.Version==null) throw new InvalidDataException("缺少安装清单。请先用完整安装包修复。");
        var result=new List<Removal>();
        var keys=new HashSet<string>(r.Files.Keys,CI);
        foreach(string name in Walk(data))
            keys.Add("data/"+name.Substring(data.Length+1).Replace('\\','/'));
        foreach(string key in keys) {
            var path=Target(root,data,key);
            var hash=Digest(path);
            if(hash==null) continue;
            string known;
            bool owned=r.Files.TryGetValue(key,out known);
            string group=Classify(key,hash==known);
            if(key=="data/"+Manifest) group=Core;
            if(!owned && Ends(key,".bjvoice.zip")) group="第三方音色包";
            if(!owned && (Ends(key,".wav") || Ends(key,".flac")) && !key.StartsWith("data/backup/")) group=Custom;
            result.Add(new Removal {Path=path,Hash=hash,Group=group,Key=key,Bytes=new FileInfo(path).Length,Remove=group==Core});
        }
        return result;
    }
    static void RemoveFiles(string data,List<Removal> list,bool system) {
        using(var tx=new Changes(data)) {
            foreach(var file in list.Where(f=>f.Remove)) tx.Replace(file.Path,file.Hash,null);
            if(system) Registry.CurrentUser.DeleteSubKey(Registration,false);
            tx.Commit();
        }
    }
    static bool Confirm(string text) {
        return MessageBox.Show(text,Title,MessageBoxButtons.YesNo,MessageBoxIcon.Warning,
            MessageBoxDefaultButton.Button2)==DialogResult.Yes;
    }
    static bool Choose(List<Removal> list) {
        var groups=list.GroupBy(f=>f.Group).ToList();
        using(var form=new Form {Text=Title+" · 卸载",Width=800,Height=565,StartPosition=FormStartPosition.CenterScreen}) {
            var box=new CheckedListBox {Dock=DockStyle.Top,Height=195,CheckOnClick=true,HorizontalScrollbar=true};
            foreach(var g in groups) box.Items.Add(String.Format("{0}    {1} 个文件    {2:N1} KiB",g.Key,g.Count(),g.Sum(f=>f.Bytes)/1024.0),g.Key==Core);
            var paths=new ListBox {Dock=DockStyle.Fill,HorizontalScrollbar=true};
            var next=new Button {Dock=DockStyle.Bottom,Height=36,Text="预览删除与保留清单"};
            var warning=new Label {Dock=DockStyle.Top,Height=54,ForeColor=System.Drawing.Color.Firebrick,
                Text="勾选需要删除的项目。删除共享 SDK 可能导致其他 MOD 停止工作。\n修改过的录音无法通过重新安装恢复。选中类别可查看文件路径。"};
            form.Controls.AddRange(new Control[]{paths,box,warning,next});
            box.SelectedIndexChanged+=(s,e)=>{
                if(box.SelectedIndex<0) return;
                paths.Items.Clear();
                paths.Items.AddRange(groups[box.SelectedIndex].Select(f=>f.Path).ToArray());
            };
            box.SelectedIndex=0;
            next.Click+=(s,e)=>{
                if(box.Visible) {
                    for(int i=0;i<groups.Count;i++)
                        foreach(var file in groups[i]) file.Remove=box.GetItemChecked(i);
                    if(!list.Any(f=>f.Group==Core && f.Remove)) {MessageBox.Show("卸载时需要移除程序文件。");return;}
                    paths.Items.Clear();
                    paths.Items.AddRange(list.OrderByDescending(f=>f.Remove).Select(f=>(f.Remove?"删除   ":"保留   ")+f.Path).ToArray());
                    box.Visible=false;
                    next.Text="确认卸载（关闭窗口可取消）";
                } else form.DialogResult=DialogResult.OK;
            };
            if(form.ShowDialog()!=DialogResult.OK) return false;
        }
        if(list.Any(f=>f.Remove && f.Group.StartsWith(Sdk)) &&
            !Confirm("共享 SDK 可能被其他 MOD 依赖，无法确认所有使用者。删除可能导致其他插件无法加载或停止工作。\n仍要删除所选 SDK 组件吗？")) return false;
        var changed=list.Where(f=>f.Remove && (f.Group==Changed || f.Group==Custom)).ToList();
        if(changed.Count>0) {
            var answer=MessageBox.Show("删除后重新安装只能恢复官方录音，无法恢复个人修改。\n是否先将所选录音备份到其他目录？",
                "录音可能永久丢失",MessageBoxButtons.YesNoCancel,MessageBoxIcon.Warning);
            if(answer==DialogResult.Cancel) return false;
            if(answer==DialogResult.Yes) using(var folder=new FolderBrowserDialog()) {
                if(folder.ShowDialog()!=DialogResult.OK) return false;
                string backup=Path.Combine(folder.SelectedPath,"BeijingBus-"+Guid.NewGuid().ToString("N"));
                foreach(var f in changed) {
                    var dest=Child(backup,f.Key);
                    Directory.CreateDirectory(Path.GetDirectoryName(dest));
                    File.Copy(f.Path,dest);
                    if(Digest(dest)!=f.Hash) throw new IOException("备份校验失败。");
                }
            }
            if(!Confirm("确定删除所选的个人录音和修改过的音频？")) return false;
        }
        return true;
    }
    static void Run(string title,Action<Action<int,int,string>> work) {
        Exception error=null;
        using(var form=new Form{Text=Title+" · "+title,Width=520,Height=155,StartPosition=FormStartPosition.CenterScreen,
                ControlBox=false,FormBorderStyle=FormBorderStyle.FixedDialog}) {
            var label=new Label{Left=20,Top=18,Width=470,Height=31,Text=title+"…"};
            var bar=new ProgressBar{Left=20,Top=58,Width=460,Height=22,Style=ProgressBarStyle.Marquee};
            form.Controls.AddRange(new Control[]{label,bar});
            form.Shown+=async (s,e)=>{
                try {
                    await System.Threading.Tasks.Task.Run(()=>work((i,total,name)=>{
                        form.Invoke(new Action(()=>{
                            bar.Style=ProgressBarStyle.Continuous;
                            bar.Maximum=total; bar.Value=i;
                            label.Text=String.Format("{0}  {1}/{2}    {3:P0}    {4}",title,i,total,(double)i/total,name);
                        }));
                    }));
                } catch(Exception ex) {error=ex;}
                finally {form.Close();}
            };
            form.ShowDialog();
        }
        if(error!=null) throw error;
    }
    static string Mode(string old) {
        if(old==null) return "迁移旧版";
        var a=BuildInfo.Version.Split('-');
        var b=old.Split('-');
        int compare=new Version(a[0]).CompareTo(new Version(b[0]));
        if(compare==0) {
            if(a.Length!=b.Length) compare=b.Length-a.Length;
            else if(a.Length==2) {
                var x=a[1].Split('.'); var y=b[1].Split('.');
                compare=String.CompareOrdinal(x[0],y[0]);
                if(compare==0) compare=(x.Length>1?int.Parse(x[1]):0).CompareTo(y.Length>1?int.Parse(y[1]):0);
            }
        }
        return compare==0?"修复":compare>0?"更新":"降级";
    }
    static void CheckIdle() {
        foreach(var name in new[]{"eurotrucks2","BeijingBus-Settings"})
            if(Process.GetProcessesByName(name).Length!=0) throw new IOException("请先关闭 "+name+"。");
    }
    static int Start(string[] args,string data) {
        bool update=args.Length==2 && args[0]=="--update";
        bool uninstall=args.Length==1 && args[0]=="--uninstall";
        if(update) {
            try {
                using(var parent=Process.GetProcessById(int.Parse(args[1])))
                    if(parent.ProcessName=="BeijingBus-Update" && !parent.WaitForExit(15000))
                        throw new IOException("请先关闭更新程序。");
            } catch(ArgumentException) {}
        }
        VerifyRegistration(data);
        var saved=Child(data,"game-root.txt");
        bool previous=File.Exists(saved);
        string root=previous?File.ReadAllText(saved):Locate();
        if(!Valid(root)) using(var folder=new FolderBrowserDialog()) {
            folder.Description="请选择 Euro Truck Simulator 2 根目录";
            if(folder.ShowDialog()!=DialogResult.OK) return 0;
            root=folder.SelectedPath;
            if(!Valid(root)) throw new IOException("请选择有效的游戏根目录。");
        }
        bool desktop=false,menu=false;
        if(!uninstall) {
            string mode=previous || File.Exists(Target(root,data,"plugins/CoachAnnouncer.dll"))?Mode(Read(root,data).Version):"安装";
            using(var form=new Form {Text=Title+" v"+BuildInfo.Version,Width=550,Height=260,StartPosition=FormStartPosition.CenterScreen}) {
                var label=new Label {Left=20,Top=16,Width=492,Height=75,Text=mode+"北京公交报站、游戏内面板及配套 SDK\n"+root+"\n已修改的录音和配置将保留。"};
                var desk=new CheckBox {Left=20,Top=95,Width=230,Text="创建桌面设置快捷方式"};
                var start=new CheckBox {Left=260,Top=95,Width=235,Text="创建开始菜单设置快捷方式"};
                var go=new Button {Left=365,Top=150,Width=135,Height=35,Text=mode,DialogResult=DialogResult.OK};
                var remove=new Button {Left=20,Top=150,Width=115,Height=35,Text="卸载…",Visible=previous,DialogResult=DialogResult.Yes};
                form.Controls.AddRange(new Control[]{label,desk,start,go,remove});
                var result=form.ShowDialog();
                if(result==DialogResult.Yes) uninstall=true;
                else if(result!=DialogResult.OK) return 0;
                desktop=desk.Checked; menu=start.Checked;
            }
        }
        CheckIdle();
        if(uninstall) {
            List<Removal> files=null;
            Run("检查安装清单",p=>files=Inventory(root,data));
            if(!Choose(files)) return 0;
            CheckIdle();
            Run("卸载",p=>RemoveFiles(data,files,true));
            MessageBox.Show("卸载完成。已保留未勾选的内容。",Title);
            return 0;
        }
        var notes=new List<string>();
        Run("安装",p=>Install(root,data,notes,true,desktop,menu,p,Confirm));
        string msg="安装完成。启动 ETS2 后允许 SDK 插件。使用小键盘 1、2、3、5 播报。";
        if(notes.Count!=0) msg+="\n\n保留或跳过 "+notes.Count+" 项\n"+String.Join("\n",notes.Take(6));
        using(var form=new Form {Text=Title,Width=600,Height=360,StartPosition=FormStartPosition.CenterScreen}) {
            var open=new Button {Text="打开设置",Height=40,Dock=DockStyle.Bottom,DialogResult=DialogResult.OK};
            var close=new Button {Text="完成",Height=40,Dock=DockStyle.Bottom,DialogResult=DialogResult.Cancel};
            form.Controls.AddRange(new Control[]{new TextBox {Multiline=true,ReadOnly=true,ScrollBars=ScrollBars.Vertical,Dock=DockStyle.Fill,Text=msg.Replace("\n","\r\n")},open,close});
            if(form.ShowDialog()==DialogResult.OK) Process.Start(Child(data,"BeijingBus-Settings.exe"));
        }
        return 0;
    }

    static int Test() {
        string root=Path.Combine(Path.GetTempPath(),Path.GetRandomFileName());
        Directory.CreateDirectory(Path.Combine(root,bin));
        try {
            File.WriteAllText(Path.Combine(root,bin,"eurotrucks2.exe"),"");
            string data=Path.Combine(root,"data");
            var notes=new List<string>();
            Install(root,data,notes);
            if(!File.ReadAllText(Path.Combine(data,"LICENSE")).Contains("GNU AFFERO GENERAL PUBLIC LICENSE") ||
                !File.ReadAllText(Path.Combine(data,"THIRD_PARTY_NOTICES.md")).Contains("AGPL-3.0-only")) return 1;
            if(!File.Exists(Path.Combine(data,"BeijingBus-Update.exe")) ||
               File.ReadAllText(Path.Combine(data,"game-root.txt"))!=root) return 2;
            foreach(string file in new[]{"CoachAnnouncer.dll","scs-telemetry.dll",@"spfPlugins\CoachAnnouncerPanel\CoachAnnouncerPanel.dll"})
                if(new FileInfo(Path.Combine(root,bin,"plugins",file)).Length<1024) return 3;
            foreach(string lang in new[]{"en.json","zh.json"}) {
                string loc=Path.Combine(root,bin,"plugins",@"spfPlugins\CoachAnnouncerPanel\localization",lang);
                string text=File.ReadAllText(loc);
                if(!text.Contains("\"QuickSettings\"") || !text.Contains("\"settings_window\"") || !text.Contains("\"setting\"")) return 4;
            }
            foreach(string item in new[]{"editor.html","editor.js","catalog.js","default.bjp","bj-en.bjvoice.zip","xiaoyuan.bjvoice.zip","xiaolijun.bjvoice.zip"})
                if(!File.Exists(Path.Combine(data,"audio",item))) return 5;
            string first=Target(root,data,"plugins/CoachAnnouncer.dll");
            string shared=Target(root,data,Telemetry);
            string ini=Child(data,"settings.ini"),wav=Child(data,"audio/bj-en.bjvoice.zip");
            File.WriteAllText(ini,"custom");
            File.WriteAllText(wav,"personal");
            File.WriteAllText(first,"previous");
            using(File.Open(shared,FileMode.Open,FileAccess.Read,FileShare.None)) {
                try {Install(root,data,notes);return 6;}
                catch(IOException) {if(File.ReadAllText(first)!="previous") return 7;}
            }
            Install(root,data,notes);
            if(File.ReadAllText(ini)!="custom" || File.ReadAllText(wav)!="personal") return 8;
            try { Target(root,data,"data/../unsafe");return 9; } catch(InvalidDataException) {}
            string extra=Child(data,"audio/personal.wav");
            File.WriteAllText(extra,"personal");
            var list=Inventory(root,data);
            if(!list.Any(f=>f.Path==wav && f.Group==Changed && !f.Remove)) return 10;
            if(!list.Any(f=>f.Path==extra && f.Group==Custom && !f.Remove) ||
                list.Any(f=>f.Group.StartsWith(Sdk) && f.Remove)) return 15;
            using(var zip=new ZipArchive(Assembly.GetExecutingAssembly().GetManifestResourceStream("payload"))) {
                foreach(var item in zip.Entries.Where(e=>IsAsset(e.FullName) || e.FullName==Spf))
                    using(var stream=item.Open())
                        if(Hash(stream)!=Digest(Target(root,data,item.FullName))) return 16;
            }
            var plugin=list.Single(f=>f.Path==first);
            var blocked=list.Single(f=>f.Key=="data/"+Manifest);
            using(File.Open(blocked.Path,FileMode.Open,FileAccess.Read,FileShare.None)) {
                try {RemoveFiles(data,new List<Removal>{plugin,blocked},false);return 11;}
                catch(IOException) {if(Digest(first)!=plugin.Hash) return 12;}
            }
            RemoveFiles(data,list,false);
            if(File.Exists(first) || !File.Exists(shared) || !File.Exists(ini) || !File.Exists(wav)) return 13;
            try {Inventory(root,data);return 14;} catch(InvalidDataException) {}
            foreach(var file in list) file.Remove=file.Path==shared || file.Path==wav;
            RemoveFiles(data,list,false);
            if(File.Exists(shared) || File.Exists(wav) || !File.Exists(extra)) return 17;
            return 0;
        } finally {Directory.Delete(root,true);}
    }
    [STAThread]
    static int Main(string[] args) {
        bool test=args.Length==1 && args[0]=="--self-test";
        try {
            if(test) return Test();
            Application.EnableVisualStyles();
            string data=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"CoachAnnouncer");
            if(CI.Equals(Application.ExecutablePath,Child(data,Maintenance))) {
                // Run a private copy so the installed maintenance binary can be removed.
                string temp=Path.Combine(Path.GetTempPath(),Guid.NewGuid().ToString("N")+".exe");
                File.Copy(Application.ExecutablePath,temp);
                Process.Start(temp,"--uninstall");
                return 0;
            }
            using(var mutex=new System.Threading.Mutex(false,@"Local\BeijingBus-Setup")) {
                try { if(!mutex.WaitOne(0)) throw new IOException("安装器已运行。"); }
                catch(System.Threading.AbandonedMutexException) {}
                try {return Start(args,data);}
                finally {mutex.ReleaseMutex();}
            }
        } catch(Exception e) {
            if(test) Console.Error.WriteLine(e);
            else MessageBox.Show(e.Message,Title,MessageBoxButtons.OK,MessageBoxIcon.Error);
            return 90;
        }
    }
}

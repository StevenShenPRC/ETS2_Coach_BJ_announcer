using System;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Net;
using System.Security.Cryptography;
using System.Threading;
using System.Threading.Tasks;
using System.Web.Script.Serialization;
using System.Windows.Forms;

class Update {
    const string Repo = "StevenShenPRC/ETS2_Coach_BJ_announcer";
    const string Raw = "https://raw.githubusercontent.com/" + Repo + "/remake/docs-web/";
    const string CN = "https://www.stevenshen.cn/ETS2-BJ/";
    const string Tokyo = "https://tokyo.stevenshen.top/ETS2-BJ/";
    const string Help = "自动下载失败，请去抖音Steven__Shen或哔哩哔哩Steven__Shen的视频中找网盘下载链接。";
    static readonly string Root = AppDomain.CurrentDomain.BaseDirectory;
    public class Release {
        public string version {get;set;}
        public string sha256 {get;set;}
        public long size {get;set;}
        public string Name {get {return "BeijingBus-Setup-v"+version+".exe";}}
        public string MirrorName {get {return "BeijingBus-Setup-latest-v"+version+".exe";}}
        public bool Valid() {
            Version v;
            return Version.TryParse(version,out v) && v.ToString()==version && v.Build>=0 && v.Revision<0 &&
                size>0 && size<1073741824 && sha256!=null && sha256.Length==64 && sha256.All(Uri.IsHexDigit);
        }
        public bool Same(Release b) {
            return b!=null && b.version==version && b.size==size && b.sha256==sha256;
        }
    }
    static WebResponse Open(string url,int timeout) {
        var req=(HttpWebRequest)WebRequest.Create(url);
        req.UserAgent="BeijingBus/"+BuildInfo.Version;
        req.Timeout=req.ReadWriteTimeout=timeout;
        req.CachePolicy=new System.Net.Cache.RequestCachePolicy(System.Net.Cache.RequestCacheLevel.NoCacheNoStore);
        var res=req.GetResponse();
        if(res.ResponseUri.Scheme!="https") { res.Close(); throw new IOException("HTTPS required"); }
        return res;
    }
    static Release Read(string site) {
        try {
            using(var res=Open(site+"metadata.json",12000))
            using(var reader=new StreamReader(res.GetResponseStream())) {
                var buf=new char[16385];
                int n=reader.ReadBlock(buf,0,buf.Length);
                if(n==buf.Length) return null;
                var r=new JavaScriptSerializer().Deserialize<Release>(new string(buf,0,n));
                return r.Valid()?r:null;
            }
        } catch {return null;}
    }
    static bool Newer(string remote,string local) {
        var diff=new Version(remote).CompareTo(new Version(local.Split('-')[0]));
        return diff>0 || (diff==0 && local.Contains("-"));
    }
    static bool Verify(string path,Release r) {
        using(var input=File.OpenRead(path))
        using(var hash=SHA256.Create())
            return input.Length==r.size && String.Equals(BitConverter.ToString(hash.ComputeHash(input)).Replace("-",""),r.sha256,StringComparison.OrdinalIgnoreCase);
    }
    static void Download(Release r,string file) {
        var tmp=file+".part";
        var github="https://github.com/"+Repo+"/releases/download/release-v"+r.version+"/";
        foreach(var url in new[]{CN+r.MirrorName,Tokyo+r.MirrorName,github+r.Name}) {
            try {
                using(var res=Open(url,30000))
                using(var input=res.GetResponseStream())
                using(var output=File.Create(tmp)) {
                    var buf=new byte[131072]; int n;
                    while((n=input.Read(buf,0,buf.Length))>0) {
                        if(output.Length+n>r.size) throw new IOException("文件超出预期大小");
                        output.Write(buf,0,n);
                    }
                }
                if(!Verify(tmp,r)) continue;
                File.Move(tmp,file);
                return;
            } catch(WebException) {} catch(IOException) {}
            finally { if(File.Exists(tmp)) File.Delete(tmp); }
        }
        throw new IOException(Help);
    }
    static Release Choose(Release github, Release cn, Release tokyo) {
        return github ?? (cn!=null && cn.Same(tokyo) ? cn : null);
    }
    static void Run(bool manual) {
        var disabled=Path.Combine(Root,"auto-update.off");
        if(!manual && File.Exists(disabled)) return;
        var sources=new[]{Raw,CN,Tokyo}.Select(s=>Task.Run(()=>Read(s))).ToArray();
        Task.WaitAll(sources);
        var r=Choose(sources[0].Result,sources[1].Result,sources[2].Result);
        if(r==null) {
            if(manual) MessageBox.Show("无法取得可信的正式版信息，请稍后重试。\n"+Help);
            return;
        }
        if(!Newer(r.version,BuildInfo.Version)) {
            if(manual) MessageBox.Show("当前版本 v"+BuildInfo.Version+"，暂无更新。");
            return;
        }
        var dir=Directory.CreateDirectory(Path.Combine(Root,"updates")).FullName;
        var file=Path.Combine(dir,r.Name);
        if(File.Exists(file) && !Verify(file,r)) File.Delete(file);
        if(!File.Exists(file)) Download(r,file);
        if(manual) MessageBox.Show("已下载 v"+r.version+"，关闭设置及游戏后自动安装。");
        while(Process.GetProcessesByName("eurotrucks2").Length>0 ||
              Process.GetProcessesByName("BeijingBus-Settings").Length>0) Thread.Sleep(3000);
        if(!manual && File.Exists(disabled)) return;
        if(!Verify(file,r)) throw new IOException(Help);
        Process.Start(new ProcessStartInfo(file,"--update "+Process.GetCurrentProcess().Id) {UseShellExecute=false});
    }
    [STAThread]
    static int Main(string[] args) {
        if(args.Contains("--self-test")) {
            var r=new Release{version="1.2.1",sha256=new string('a',64),size=100};
            return r.Valid() && r.Name=="BeijingBus-Setup-v1.2.1.exe" && r.MirrorName=="BeijingBus-Setup-latest-v1.2.1.exe" && Choose(null,r,null)==null && Choose(null,r,r)==r &&
                Newer("1.10.0","1.9.9") && Newer("1.2.1","1.2.1-beta.1") &&
                !Newer("1.2.1","1.2.1") && !Newer("1.2.0","1.2.1") ? 0:1;
        }
        bool manual=args.Contains("--manual"), owner;
        ServicePointManager.SecurityProtocol=SecurityProtocolType.Tls12;
        using(var mutex=new Mutex(true,@"Local\ETS2CoachBJUpdate",out owner)) {
            if(!owner) { if(manual) MessageBox.Show("正在检查或等待安装更新。"); return 0; }
            try { Run(manual); return 0; }
            catch(Exception e) { MessageBox.Show(e.Message.Contains(Help)?Help:e.Message+"\n"+Help,"北京公交报站更新"); return 1; }
        }
    }
}

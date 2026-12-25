using System;
using System.Diagnostics;
using System.IO;
using Map = System.Collections.Generic.Dictionary<string,object>;

static class SettingsBridgeTest {
    static int Main(string[] args) {
        try { Run(args); return 0; }
        catch (Exception err) { Console.Error.WriteLine(err.GetType().Name+" "+err.Message); return 1; }
    }
    static void Run(string[] args) {
        var root = Path.Combine(Path.GetTempPath(),"BJBridge-"+Guid.NewGuid());
        Directory.CreateDirectory(Path.Combine(root,"audio"));
        try {
            File.WriteAllText(Path.Combine(root,"settings.ini"),"volume=47\nfuture=keep\n");
            var client = new SettingsStore(root,0);
            bool online;
            var first = client.SyncPids(null,0,false,out online,new int[0]);
            if (online || (int)first["volume"]!=47) throw new Exception("INI import");
            var start = new ProcessStartInfo(args[0],"--serve \""+root+"\"") {
                UseShellExecute=false, RedirectStandardInput=true, RedirectStandardOutput=true
            };
            using (var child = Process.Start(start)) {
                try {
                    var ready = child.StandardOutput.ReadLineAsync();
                    if (!ready.Wait(10000) || ready.Result!="ready") throw new Exception("server startup");
                    int[] pid={child.Id};
                    var before=client.SyncPids(null,0,true,out online,pid);
                    if (!online || (int)before["volume"]!=47) throw new Exception("native read");
                    var patch=new Map{{"volume",29},{"metadata",new Map{{"test","站名"}}}};
                    var saved=client.SyncPids(patch,(int)before["revision"],true,out online,pid);
                    if (!online || (int)saved["volume"]!=29) throw new Exception("native save");
                    try {
                        client.SyncPids(patch,(int)before["revision"],true,out online,pid);
                        throw new Exception("accepted stale change");
                    } catch (InvalidOperationException) {}
                } finally {
                    if (!child.HasExited) child.StandardInput.WriteLine("quit");
                    if (!child.WaitForExit(5000)) { child.Kill(); child.WaitForExit(); }
                }
                if (child.ExitCode!=0) throw new Exception("server shutdown");
            }
            var last=client.SyncPids(null,0,false,out online,new int[0]);
            if (online || (int)last["volume"]!=29 || (string)((Map)last["metadata"])["test"]!="站名"
                || (string)((Map)last["legacy"])["future"]!="keep") throw new Exception("cross-language round trip");
            Console.WriteLine("Offline -> named pipe -> offline OK");
        } finally { Directory.Delete(root,true); }
    }
}

using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Security.Cryptography;

// Called inside the installer transaction, after the new payload has been verified.
// The caller owns the runtime root, reports the backup path and commits or rolls back.
internal static class LegacyRemoval {
    internal const string Product = "ViceWave · 罪城声浪 v3.2.4 正式版";
    static readonly string[] Known = {
        "F5D1BC2F4DE001BEFB773F8E204C921E896CBC110B2DF8E8BE9147FB94D551DE",
        "6F12A63F23D9E153768741B54EC64F211E6CD6340E4EFAC7F906D116393196A6",
        "73F44BEBA37B6F079601CE5DF54B4AA3D618D295FFE62F6EAEABB1F464DD9260",
        "5A42FB6BC715DC971A03BD47662DA383B3B71C173574A135C8678855894D102A"
    };
    static void CheckPath(string p) {
        for(var d = new DirectoryInfo(Path.GetFullPath(p)); d != null; d = d.Parent)
            if ((File.GetAttributes(d.FullName) & FileAttributes.ReparsePoint) != 0)
                throw new IOException("检测到重定向路径，已停止清理。");
    }
    static string Hash(string p) {
        using(var f=File.OpenRead(p))
        using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(f)).Replace("-","");
    }
    internal static string[] Scan(string core) {
        CheckPath(core);
        string dir=Path.Combine(Path.GetFullPath(core),"plugins");
        if(!Directory.EnumerateFileSystemEntries(core).Any(x=>String.Equals(Path.GetFileName(x),"plugins",StringComparison.OrdinalIgnoreCase)))return new string[0];
        CheckPath(dir);
        var found=new List<string>();
        foreach(var path in Directory.EnumerateFileSystemEntries(dir)) {
            string name=Path.GetFileName(path).ToLowerInvariant();
            if(!new[]{"vicewave.asi","vicewave.asi.off","vicewave.asi.disabled","vicesubnative.asi","vicesubnative.asi.disabled","vicesubnative.asi.off"}.Contains(name))continue;
            CheckPath(path);
            if(!name.StartsWith("vicewave.") || !Known.Contains(Hash(path)))
                throw new IOException("发现未核实的旧字幕插件，已保留。请先用原版卸载工具处理 "+name);
            found.Add(path);
        }
        return found.ToArray();
    }
    internal static Action Uninstall(string core,string backup) {
        var files=Scan(core);
        if(files.Length==0)return delegate{};
        CheckPath(backup);
        if(Directory.EnumerateFileSystemEntries(backup).Any())throw new IOException("请使用空的独立备份目录。");
        string root=Path.GetFullPath(core).TrimEnd('\\')+"\\";
        if((Path.GetFullPath(backup).TrimEnd('\\')+"\\").StartsWith(root,StringComparison.OrdinalIgnoreCase))
            throw new IOException("备份目录须位于运行目录外。");
        var moved=new Stack<Tuple<string,string>>();
        Action undo=delegate {
            while(moved.Count>0) {
                var item=moved.Peek();
                File.Move(item.Item2,item.Item1);
                moved.Pop();
            }
        };
        try {
            foreach(var p in files) {
                string dest=Path.Combine(backup,Path.GetFileName(p)+".backup");
                CheckPath(p);
                string expected=Hash(p);
                if(!Known.Contains(expected))throw new IOException("旧版文件已变化。");
                File.Move(p,dest);
                moved.Push(Tuple.Create(p,dest));
                if(Hash(dest)!=expected)throw new IOException("旧版备份校验失败。");
            }
            return undo;
        } catch { undo(); throw; }
    }
}

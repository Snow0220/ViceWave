// ViceWave.Manager.cs — Windows x64, .NET Framework 4.8, C# 5
using System;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Drawing;
using System.Windows.Forms;
using System.Collections.Generic;
using System.Security.Cryptography;
using System.Text.RegularExpressions;
using System.Threading.Tasks;
[assembly:System.Reflection.AssemblyVersion("3.2.3.0")]

sealed partial class Manager {
    static readonly string[,] Baseline = {
        {"ViceWave.asi","73f44beba37b6f079601ce5df54b4aa3d618d295ffe62f6eaeabb1f464dd9260"},
        {"ViceWave/program.json","9b2b13e574149cfd449d4afc0bfbc6a653debe92af340dee489692d6149d71fd"},
        {"ViceWave/Overlay68/overlay.py","b0bacaf719172dd4706da25f96a705d13d905c4e0afaf678a3febd81c71bddcc"},
        {"ViceWave/Overlay68/PoliceChannelOverlay.qml","50b92d395f25ecc95b0771a469e1e3c1e9cdad91e2f26ca646d36c8eca20f022"},
        {"ViceWave/Overlay68/Panel66.qml","87754a82dff7183e772d7606946cb952d6fc0c71a8c004b54e47a04bb6773dba"},
        {"ViceWave/catalog.vsc","3c642c7553ffd3919853bafc48d94a53a7b1b2a54a5b5c3611497513fc561739"},
        {"ViceWave/music.vsmd","72768a95ab57922fb19adeecaa2b88fdb1a4539e20d3670d96df090c69d48f6e"},
        {"ViceWave/police.vspd","cdb5fbe4aad47d7906330b924cf085912bd48f3256ec1d63af6ace0faed2aeb7"}
    };
    const string ProxyHash="4F0C77856F902FCB704EEE4FCD58327244E3A00B4736A515614806D82C631F86";
    static readonly string[] Runners={"vodka.exe","larp.exe","larp-cn.exe"};
    const string Overlay=@"plugins\ViceWave\Overlay68\runtime\ViceWave.exe";
    static string Hash(string path) {
        using(var f=File.OpenRead(path))
        using(var h=SHA256.Create()) return BitConverter.ToString(h.ComputeHash(f)).Replace("-","");
    }
    static string Vise(string raw) {
        string s=(raw??"").Trim();
        if(!Regex.IsMatch(s,@"^[vV]?[0-9]{1,5}(\.[0-9]{1,5}){2,3}$")) return "版本未知";
        int[] parts=s.TrimStart(new char[]{'v','V'}).Split(new char[]{'.'}).Select(x=>int.Parse(x)).ToArray();
        if(parts.Any(x=>x>65535)) return "版本未知";
        Array.Resize(ref parts,4);
        int c=new Version(parts[0],parts[1],parts[2],parts[3]).CompareTo(new Version(0,9,0,0));
        return c==0?"目标版本 · 待验证":c<0?"低于目标":"高于目标";
    }
    static string Proxy(long length,string hash) {
        return length==893176 && String.Equals(hash,ProxyHash,StringComparison.OrdinalIgnoreCase)?"反馈样本一致":"来源未核实";
    }
    static void CheckPath(string path) {
        if((File.GetAttributes(path)&FileAttributes.ReparsePoint)!=0) throw new InvalidDataException("跳过链接");
    }
    sealed class Row {
        public string Name,State,Detail="";
        public bool Found,Attention;
        public Row(string name){Name=name;}
    }
    static Row Inspect(string root,string name,string expected) {
        Row r=new Row(name);
        try {
            string p=root;
            foreach(string seg in name.Replace('\\','/').Split(new char[]{'/'})) {p=Path.Combine(p,seg); CheckPath(p);}
            if(Directory.Exists(p)) throw new InvalidDataException("不是普通文件");
            r.Found=true; r.State="已找到";
            if(expected!=null) {
                r.Detail=Hash(p);
                r.State=String.Equals(r.Detail,expected,StringComparison.OrdinalIgnoreCase)?"基线一致":"与基线不同";
                r.Attention=r.State!="基线一致";
            } else if(name=="vise_core.dll") {
                r.Detail=FileVersionInfo.GetVersionInfo(p).FileVersion??"";
                r.State=Vise(r.Detail); r.Attention=r.State!="目标版本 · 待验证";
                r.Detail+="  /  PF11 目标 0.9.0，未验证加载状态";
            } else if(name=="version.dll") {
                r.Detail=Hash(p); r.State=Proxy(new FileInfo(p).Length,r.Detail);
            }
        } catch(FileNotFoundException) {r.State="缺失";r.Attention=true;}
        catch(DirectoryNotFoundException) {r.State="缺失";r.Attention=true;}
        catch(Exception e) {r.State="无法核对";r.Detail=e.Message;r.Attention=true;}
        return r;
    }
    sealed class Report {
        public List<Row> Rows=new List<Row>();
        public string Summary,Overview;
    }
    static Dictionary<string,object> ReadMap(string path) {
        CheckPath(path);
        if(new FileInfo(path).Length>524288)throw new InvalidDataException("清单过大");
        var parser=new System.Web.Script.Serialization.JavaScriptSerializer {MaxJsonLength=524288,RecursionLimit=12};
        var map=parser.DeserializeObject(File.ReadAllText(path)) as Dictionary<string,object>;
        if(map==null)throw new InvalidDataException("清单格式未知");
        return map;
    }
    static string Field(Dictionary<string,object> m,string k) {
        object v;return m!=null && m.TryGetValue(k,out v)?v as string:null;
    }
    static string EntryStatus(string root,Row core,List<Row> rows) {
        if(!core.Found || core.State=="无法核对")return "";
        const string entry="xinput1_4.dll";
        string file=Path.Combine(root,".vise-install-manifest.json");
        if(!File.Exists(file)) {
            rows.Add(new Row("VISE / 本地安装记录"){State="未找到",Attention=true,Detail="无本地安装记录，无法核对默认入口。"});
            return "缺少 VISE 安装记录，入口待核实。手动安装可能没有记录。";
        }
        var mark=new Row("VISE / 本地安装记录"){State="需复核",Attention=true};
        rows.Add(mark);
        try {
            var install=ReadMap(file);
            if(Field(install,"schema")!="vise.installer_manifest.v1")throw new InvalidDataException("安装记录格式未知");
            object obj;
            if(!install.TryGetValue("file_hashes",out obj))throw new InvalidDataException("无文件摘要");
            var hashes=obj as Dictionary<string,object>;
            foreach(string key in new[]{"vise_core.dll","vise-bundle.json",entry})
                if(!Regex.IsMatch(Field(hashes,key)??"",@"\A[a-fA-F0-9]{64}\z"))throw new InvalidDataException("缺少摘要 "+key);
            var check=Inspect(root,"vise_core.dll",Field(hashes,"vise_core.dll"));
            var bundle=Inspect(root,"vise-bundle.json",Field(hashes,"vise-bundle.json"));
            if(check.Attention || bundle.Attention)throw new InvalidDataException("核心或版本清单与安装记录不一致");
            var info=ReadMap(Path.Combine(root,"vise-bundle.json"));
            string version=Field(info,"version");
            if(Field(info,"schema")!="vise.bundle_manifest.v1" || Field(info,"core_library")!="vise_core.dll" ||
               Field(info,"platform")!="windows-x64" || Field(info,"entry_proxy")!=entry || Vise(version)=="版本未知")
                throw new InvalidDataException("仅核对已识别的 Windows x64 清单与入口");
            if(core.State=="版本未知") {
                core.State=Vise(version);
                core.Attention=core.State!="目标版本 · 待验证";
                core.Detail=version+"  /  依据本地安装记录与核心哈希，加载状态未知";
            } else if(core.State!=Vise(version))throw new InvalidDataException("版本字段冲突");
            mark.State="本地记录一致";mark.Attention=false;
            mark.Detail="VISE "+version+" · 核心与清单哈希一致，未验证发布者";
            Row live=Inspect(root,entry,Field(hashes,entry));
            rows.Add(live);
            if(!live.Attention){live.State="本地记录一致";return "";}
            if(live.State=="缺失" && Inspect(root,entry+".off",Field(hashes,entry)).State=="基线一致") {
                live.State="入口已改名";
                live.Detail="xinput1_4.dll.off 与本地安装记录匹配，原文件名缺失";
                return "VISE 默认入口文件已改名为 xinput1_4.dll.off，可能已停用。请核对停用意图及其他加载器，勿直接覆盖。";
            }
            return "VISE 默认入口缺失或与本地记录不符，请核对加载方式。";
        } catch(Exception e) { mark.Detail=e.Message;return "VISE 安装记录需复核，未确认默认入口。"; }
    }
    static bool Ready(Report r){return r.Rows.All(x=>!x.Attention);}
    static Report Scan(string root,bool patch){
        CheckTree(root);var r=new Report();string folder=ModFolder(root);
        foreach(var a in Assets().Where(a=>a.name.EndsWith(".dll")&&a.name.StartsWith("mods/")||a.name.EndsWith("catalog.vsc")||a.name.EndsWith("overlay15_4.py")||a.name.EndsWith("runtime/ViceWave.exe")||a.name.EndsWith("program.json")))
            r.Rows.Add(Inspect(root,a.name.Replace("mods/",folder+"/"),a.hash));
        r.Overview="原生模组目录  "+Path.Combine(root,folder);
        r.Summary=Ready(r)?"核心文件已核对，游戏内加载待验证。":"请检查独立版文件。";
        return r;
    }
    static readonly string[] Patterns={
        @"\[ViceWave\]\s+Qt prior PID=\d+ parentMissing=1\b",
        @"\[ViceWave\]\s+Qt job unavailable\b",
        @"\[ViceWave\]\s+Qt recovery reason=stall attempt=\d+",
        @"\[ViceWave\]\s+Qt recovery reason=exit attempt=\d+",
        @"\[ViceWave\]\s+Qt recovery reason=launch attempt=\d+",
        @"\[ViceWave\]\s+Qt recovery reason=stop\b",
        @"\[ViceWave\]\s+Qt recovery exhausted; native HUD",
        @"plugin hud faulted:.*(EXCEPTION_ACCESS_VIOLATION|0xc0000005)"
    };
    static int[] CountEvents(IEnumerable<string> lines) {
        int[] a=new int[9];
        foreach(string line in lines) for(int i=0;i<Patterns.Length;i++)
            if(Regex.IsMatch(line,Patterns[i],RegexOptions.IgnoreCase)) {
                a[i]++;
                if(i==7 && Regex.IsMatch(line,@"\bUSER32\.dll\b",RegexOptions.IgnoreCase)) a[8]++;
            }
        return a;
    }
    static string ReadLog(string path) {
        CheckPath(path);
        Queue<string> tail=new Queue<string>();
        using(var file=File.Open(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite)) {
            if(file.Length>16777216) throw new InvalidDataException("日志超过 16 MiB");
            using(var reader=new StreamReader(file,true)) {
                string line;
                while((line=reader.ReadLine())!=null) {
                    if(tail.Count==5000) tail.Dequeue();
                    tail.Enqueue(line);
                }
            }
        }
        var a=CountEvents(tail);
        return "日志  ·  末尾 "+tail.Count+" 行\r\n\r\n"+
            "VW-002   父进程缺失记录 "+a[0]+"   托管失败 "+a[1]+"\r\n"+
            "VW-003   停滞 "+a[2]+"   退出 "+a[3]+"   启动失败 "+a[4]+"\r\n"+
            "请求退出 "+a[5]+"   重试耗尽 "+a[6]+"\r\n"+
            "VW-004   HUD 访问异常 "+a[7]+"   同行含 USER32 "+a[8]+"\r\n\r\n"+
            "可能跨多次启动。恢复记录不代表成功，零记录也不能排除故障。";
    }
    sealed class Watch {
        string key; long since,last;
        public bool Update(string id,long now) {
            if(id==null || id!=key || now<last || now-last>5000) {key=id;since=now;}
            last=now;
            return key!=null && now-since>=15000;
        }
    }
    static List<string> Detect(IEnumerable<string> paths) {
        var hits=new List<string>();
        foreach(string path in paths) {
            if(!LocalPath(path)) continue;
            try {
                string p=Path.GetFullPath(path).TrimEnd(new char[]{Path.DirectorySeparatorChar})+Path.DirectorySeparatorChar;
                CheckTree(p);
                if(!hits.Contains(p,StringComparer.OrdinalIgnoreCase) &&
                    Eligible(p)) hits.Add(p);
            } catch(IOException) {} catch(UnauthorizedAccessException) {} catch(ArgumentException) {}
        }
        return hits;
    }
    const int Beta=2, Revision=3;
    static bool LocalPath(string path) {
        if(Path.DirectorySeparatorChar=='/') return !String.IsNullOrEmpty(path) && path.StartsWith("/") && !path.StartsWith("//") && path.IndexOfAny(new[]{'\r','\n','\0'})<0;
        if(String.IsNullOrEmpty(path) || !Regex.IsMatch(path,@"^[A-Za-z]:\\") ||
           path.IndexOfAny(new[]{'\r','\n','\0'})>=0) return false;
        try {
            var drive=new DriveInfo(Path.GetPathRoot(path));
            return drive.DriveType==DriveType.Fixed || drive.DriveType==DriveType.Removable;
        } catch {return false;}
    }
    static void CheckTree(string path) {
        for(var dir=new DirectoryInfo(path);dir!=null;dir=dir.Parent) CheckPath(dir.FullName);
    }
    static string Preferences() {
        string home=Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
        if(!LocalPath(home)) throw new IOException("本地设置目录不可用");
        return Path.Combine(home,"ViceWave.Manager","preferences.v32");
    }
    static void SaveTo(string file,string folder) {
        if(folder!="" && !LocalPath(folder)) throw new InvalidDataException("仅记忆本地磁盘目录");
        string parent=Path.GetDirectoryName(file);
        Directory.CreateDirectory(parent);
        CheckTree(parent);
        string temp=Path.Combine(parent,Guid.NewGuid().ToString("N")+".tmp");
        try {
            using(var f=new FileStream(temp,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            using(var w=new StreamWriter(f)) {
                w.WriteLine("ViceWave.Manager/1");w.WriteLine(folder);w.Flush();f.Flush(true);
            }
            if(File.Exists(file)) {CheckPath(file);File.Replace(temp,file,null);}
            else File.Move(temp,file);
        } finally {if(File.Exists(temp))File.Delete(temp);}
    }
    static string LoadFrom(string file) {
        if(!File.Exists(file)) return "";
        CheckTree(Path.GetDirectoryName(file));CheckPath(file);
        if(new FileInfo(file).Length>8192)throw new InvalidDataException("设置文件过大");
        string[] lines=File.ReadAllLines(file);
        if(lines.Length!=2 || lines[0]!="ViceWave.Manager/1" ||
           (lines[1]!="" && !LocalPath(lines[1]))) throw new InvalidDataException("保存的目录无效");
        return lines[1];
    }
    static int CompareManifest(string[] lines) {
        if(lines.Length!=3 || lines[0]!="ViceWave.Manager/1" || lines[1]!="channel=beta" ||
           !Regex.IsMatch(lines[2],@"\Aversion=3\.0\.0-beta\.[1-9][0-9]{0,5}(?:\.[1-9][0-9]{0,5})?\z"))
            throw new InvalidDataException("仅接受 ViceWave.Manager/1 的 3.0.0 Beta 清单");
        var parts=lines[2].Substring("version=3.0.0-beta.".Length).Split(new char[]{'.'});
        int cmp=int.Parse(parts[0]).CompareTo(Beta);
        return cmp!=0?cmp:(parts.Length==1?0:int.Parse(parts[1])).CompareTo(Revision);
    }
    static void Require(bool ok,string name) {if(!ok)throw new InvalidDataException(name);}
    static void SelfTest(string sample) {
        Require(Vise("v0.9.0.0")=="目标版本 · 待验证","target");
        Require(Vise("0.10.0")=="高于目标" && Vise("0.8.99")=="低于目标","numeric");
        Require(Vise("0.9.0-beta")=="版本未知" && Vise("0.9.0.65536")=="版本未知","unknown");
        Require(Proxy(893176,ProxyHash)=="反馈样本一致" && Proxy(1,ProxyHash)=="来源未核实","proxy");
        var w=new Watch();
        for(int i=0;i<15000;i+=1500) Require(!w.Update("A",i),"early");
        Require(w.Update("A",15000) && !w.Update("B",16000) && !w.Update("B",35000),"watch");
        int[] a=CountEvents(new[]{"[ViceWave] Qt recovery reason=stall attempt=1",
            "plugin hud faulted: EXCEPTION_ACCESS_VIOLATION at USER32.dll","client=0","USER32.dll"});
        Require(a[2]==1 && a[7]==1 && a[8]==1 && a.Sum()==3,"log");
        using(var bannerStream=typeof(Manager).Assembly.GetManifestResourceStream("banner.png"))
        using(var banner=Image.FromStream(bannerStream)) Require(banner.Width==1586&&banner.Height==992,"banner");
        string[] m={"ViceWave.Manager/1","channel=beta","version=3.0.0-beta."+Beta+"."+Revision};
        Require(CompareManifest(m)==0,"same");
        m[2]="version=3.0.0-beta."+Beta;Require(CompareManifest(m)<0,"previous");
        m[2]="version=3.0.0-beta."+Beta+"."+(Revision+1);Require(CompareManifest(m)>0,"revision");
        m[2]="version=3.0.0-beta."+(Beta+1);Require(CompareManifest(m)>0,"new");
        if(Beta>1){m[2]="version=3.0.0-beta."+(Beta-1)+".5";Require(CompareManifest(m)<0,"older");}
        foreach(var bad in new[]{"version=3.0.0-beta.0","version=3.0.0-beta.05","version=3.0.0-beta.6.exe","version=3.0.1-beta.6"}) {
            m[2]=bad;bool rejected=false;
            try {CompareManifest(m);} catch(InvalidDataException){rejected=true;}
            Require(rejected,"manifest");
        }
        Require(!LocalPath(@"\\server\share") && !LocalPath(@"C:relative"),"paths");
        string sandbox=Path.Combine(Path.GetTempPath(),"VW-"+Guid.NewGuid().ToString("N"));
        string cfg=Path.Combine(sandbox,"preferences.v32");
        try {
            string testPath=Path.Combine(sandbox,"中文 目录");
            string runner=Path.Combine(sandbox,"larp.exe");
            Directory.CreateDirectory(sandbox);
            try {
                File.WriteAllText(runner,"fixture");
                Require(Detect(new[]{sandbox,sandbox,null}).Count==1,"detect");
                var empty=Scan(sandbox,false);
                Require(empty.Overview.Contains("0/5") && empty.Summary.Contains("五件套"),"missing");
            } finally {File.Delete(runner);}
            SaveTo(cfg,testPath);Require(LoadFrom(cfg)==testPath,"remember");
            SaveTo(cfg,"");Require(LoadFrom(cfg)=="","forget");
            File.WriteAllText(cfg,"damaged");bool badConfig=false;
            try {LoadFrom(cfg);} catch(InvalidDataException){badConfig=true;}
            Require(badConfig,"damaged");
        } finally {
            if(File.Exists(cfg))File.Delete(cfg);
            if(Directory.Exists(sandbox))Directory.Delete(sandbox,false);
        }
        if(sample==null) return;
        Report r=Scan(sample,true);
        Require(r.Rows.Count==5 && r.Rows.All(x=>x.State=="基线一致"),"PF11");
        Require(r.Overview.Contains("5/5") && !r.Overview.Contains("VISE"),"patch overview");
        Require(Detect(new[]{sample}).Count==0,"ignore patch");
        Require(Scan(sample,false).Rows.Any(x=>x.Name=="vise_core.dll" && x.State=="缺失"),"wrong folder");
    }
    static string Isolated=null;
    static void LockCopy(string dir){
        CheckTree(dir);
        Require(String.Equals(dir.TrimEnd(Path.DirectorySeparatorChar),Isolated.TrimEnd(Path.DirectorySeparatorChar),StringComparison.OrdinalIgnoreCase)
           &&File.ReadAllText(SafePath(dir,".vicewave-test-copy")).Trim()=="ViceWave isolated copy","隔离副本标记或路径不匹配");
    }
    [STAThread] static int Main(string[] args) {
        try {
#if VWQA
            if(args.Length==2 && args[0]=="--qa32"){Test32(args[1]);return 0;}
#endif
#if VWQA
            if(args.Length==2 && args[0]=="--update-test"){UpdateTests(args[1]);return 0;}
            if(args.Length==2 && args[0]=="--sandbox"){
                Isolated=ResolveInput(args[1]);
                Require(Path.GetFileName(Isolated.TrimEnd(Path.DirectorySeparatorChar)).StartsWith("VODKA-",StringComparison.OrdinalIgnoreCase),"请使用 VODKA- 开头的独立副本");
                LockCopy(Isolated);return StartUI(false);
            }
            if(args.Length==2 && args[0]=="--verify-game") {
                Console.SetOut(new StreamWriter(Console.OpenStandardOutput(),new System.Text.UTF8Encoding(false)){AutoFlush=true});
                var report=Scan(args[1],false);
                Console.WriteLine(HomeStatus(report,false));Console.WriteLine(report.Overview);
                Console.WriteLine(report.Summary);
                foreach(Row row in report.Rows.Where(x=>x.Attention))Console.WriteLine(row.Name+"  "+row.State);
                if(!Ready(report))return 3;
                return 0;
            }
            
            if(args.Length==1 && args[0]=="--core-test") {SelfTest(null);PathTests();
                string lockTest=TestRoot();
                try{
                 Isolated=lockTest;bool refused=false;
                 try{LockCopy(lockTest);}catch(FileNotFoundException){refused=true;}
                 Require(refused,"missing marker");
                 File.WriteAllText(Path.Combine(lockTest,".vicewave-test-copy"),"ViceWave isolated copy");
                 LockCopy(lockTest);
                 refused=false;try{LockCopy(Path.GetTempPath());}catch(InvalidDataException){refused=true;}
                 Require(refused,"different target");Console.WriteLine("Isolation lock OK");
                }finally{Isolated=null;Directory.Delete(lockTest,true);}
                return 0;}
            if(args.Length==2 && args[0]=="--self-test"){SelfTest(args[1]);return 0;}
            if(args.Length==1 && args[0]=="--ui-smoke")return StartUI(true);
#endif
            if(args.Length==0)return StartUI(false);
            return 2;
        } catch(Exception e){ Console.Error.WriteLine(e);if(args.Length==0)MessageBox.Show(e.ToString(),"ViceWave");return 1;}
    }
    static string HomeStatus(Report r,bool isPatch){
        if(isPatch)return r.Rows.Any(x=>x.Attention)?"补丁文件有差异":"补丁文件已核对";
        if(r.Rows.Any(x=>x.State=="入口已改名"))return "默认加载方式可能已停用";
        if(r.Rows.All(x=>x.State=="缺失"))return "未找到字幕文件";
        if(Ready(r))return "字幕文件检查通过";
        if(r.Rows.Any(x=>x.Attention))return "部分字幕文件缺失或版本不同";
        return "字幕文件匹配，运行环境待核对";
    }
}



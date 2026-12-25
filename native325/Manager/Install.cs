using System;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Linq;
using System.Diagnostics;
using System.Collections.Generic;
using System.Security.Cryptography;
sealed partial class Manager {
 sealed class Asset{
  public string copy,name,hash,old;public bool dep;public long offset,size;
  public Asset(string line){var f=line.Split(new[]{'|'});dep=f[0]=="D";name=f[1];hash=f[2];old=f[3];offset=long.Parse(f[4]);size=long.Parse(f[5]);}
 }
 static IEnumerable<Asset> Retired(){
  foreach(string n in new[]{"plugins/ViceWave/Overlay68/AutoDetect.off","plugins/ViceWave/installed-681.txt"})
   yield return new Asset("S|"+n+"|-|-|0|0");
 }
 static bool ResetRecord(string mode){return mode=="重置字幕"||mode=="恢复重置";}
 static Dictionary<string,Asset> Restorable(string mode){
  return (ResetRecord(mode)?Assets().Where(Payload).Concat(Retired()):Assets().Where(Owned)).ToDictionary(a=>a.name);
 }
 static readonly Dictionary<string,string> PriorNative=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase){
  {"VWNative15_1.dll","FA88B116A2C7FB39150D4847209B95E38934A01A333B998870187CE0644DB928"},
  {"VWNative15_2.dll","9DB8C6E85DBB3458E9053CE050E976EAC1DAC2D759EA894C769512E64FDE0326"},
  {"VWNative15_3.dll","E0F0299C41F1D3E3BF388D44B091071482BDF44BF2DAFB1F62FF22D550ED9153"},
  {"VWNative15_4.dll","0C85B87553E5B51D5F687646F1F3E09ED16AD517F6CF1F3382CC2E5A466AF55B"}
 };
 static string BaseDll(string n){
  foreach(var suffix in new[]{".off",".disabled"})if(n.EndsWith(suffix,StringComparison.OrdinalIgnoreCase))return n.Substring(0,n.Length-suffix.Length);
  return n;
 }
 static bool LegacyName(string n){
  var pair=n.Split('/');
  if(pair.Length==2&&(pair[0]=="mod"||pair[0]=="mods")&&PriorNative.ContainsKey(BaseDll(pair[1])))return true;
  return new[]{"plugins/ViceWave.asi","plugins/ViceWave.asi.disabled","plugins/ViceWave.asi.off"}.Contains(n,StringComparer.OrdinalIgnoreCase);}
 static bool Payload(Asset a){
  return !a.dep&&(a.name=="mods/ViceWave.dll"||a.name=="mod/ViceWave.dll"||LegacyName(a.name)||a.name.StartsWith("plugins/ViceWave/",StringComparison.Ordinal));
 }
 static Asset[] Assets(){
  using(var r=new StreamReader(typeof(Manager).Assembly.GetManifestResourceStream("Index.txt")))
   return r.ReadToEnd().Split(new[]{'\n'},StringSplitOptions.RemoveEmptyEntries).Select(l=>new Asset(l.Trim())).ToArray();
 }
 static string SafePath(string dir,string name){
  string file=dir;
  foreach(string part in name.Split(new[]{'/'})){
   if(part.Length==0||part=="."||part==".."||part.Contains(":")||part.Contains("\\"))throw new IOException("无效路径");
   file=Path.Combine(file,part);
   try{CheckPath(file);}catch(FileNotFoundException){}catch(DirectoryNotFoundException){}
  }
  return file;
 }
 static string Existing(string f){
  if(Directory.Exists(f))throw new IOException("同名文件夹 "+f);
  if(!File.Exists(f))return "-";CheckPath(f);return Hash(f);
 }
 static void CheckRunningHost(string dir){
  int self;using(var app=Process.GetCurrentProcess())self=app.Id;
  foreach(var proc in Process.GetProcesses())using(proc){
   if(proc.Id==self)continue;
   string path=null;try{path=proc.MainModule.FileName;}catch(System.ComponentModel.Win32Exception){}catch(InvalidOperationException){}catch(NotSupportedException){}
   if(path!=null&&String.Equals(KeyDir(Path.GetDirectoryName(path)),KeyDir(dir),StringComparison.OrdinalIgnoreCase))
    throw new IOException("请先关闭运行目录内的 "+Path.GetFileName(path));
  }
 }
 static void Quiet(){
  foreach(var n in Runners.Concat(DuskHosts).Concat(new[]{"SESsion-launcher.exe"}).Select(Path.GetFileNameWithoutExtension).Concat(new[]{"ViceWave","ViceSubOverlay","vodka-launcher","larp-launcher","VODKA Nexus","game_scarlett_master"}))
   foreach(var p in Process.GetProcessesByName(n))using(p)throw new IOException("请先正常关闭 "+n+" 后重试。");
  foreach(var p in Process.GetProcesses())using(p){try{if(p.ProcessName.StartsWith("GTA6lmb",StringComparison.OrdinalIgnoreCase))throw new IOException("请先退出 GTA6lmb 启动器。");}catch(InvalidOperationException){}}
 }
 sealed class Plan{
  public bool maintenance,reset; public int skipped; public string source; public string dir,mode;public bool legacy,third,has;public List<Asset> changes=new List<Asset>();
  public Dictionary<string,string> before=new Dictionary<string,string>();
  public bool OnlyLicenses {get{return !reset&&changes.Count>0&&changes.All(LicenseFile);}}
  public string Id(){return mode+"|"+String.Join(";",changes.Select(x=>x.name+":"+before[x.name]+":"+x.hash));}
 }
 static Plan Decide(string dir,bool full,bool staging=false,bool reset=false){
  if(Isolated!=null)LockCopy(dir);
  if(Detect(new[]{dir}).Count!=1)throw new IOException("请重新选择启动器运行目录。");
  CheckTree(dir);
  if(!staging&&Directory.GetDirectories(dir,"ViceWave-stage-*").Length!=0)throw new IOException("发现上次遗留的临时目录，请先查验备份和安装状态。");
  Func<string,string> file=n=>SafePath(dir,n);
  Func<string,bool> exists=n=>File.Exists(file(n));
  if(exists("game_scarlett_master.exe"))throw new IOException("不支持此目录，请核对启动器位置。");
  var all=Assets();string folder=ModFolder(dir);
  if(dir.TrimEnd('\\').Length>=224)throw new IOException("运行目录过长，请选择更短的启动器路径。");
  if(folder=="mod")foreach(var a in all)if(a.name=="mods/ViceWave.dll")a.name="mod/ViceWave.dll";
  string entry=folder+"/ViceWave.dll";
  var p=new Plan{dir=dir,has=exists(entry),third=!Known(dir),reset=reset};
  var legacy=LegacyRemoval.Scan(dir).Select(n=>"plugins/"+Path.GetFileName(n)).ToList();
  var known=all.Single(a=>a.name==entry);
  if(p.has && Existing(file(entry))!=known.hash &&
     Existing(file(entry))!="B19BEF0D5BA61B5907E24780BAB9C5DE1F7D594D91EA4A42A8232BB3FDFF08AC" &&
     Existing(file(entry))!="AB35746AE2F63A62A32769E7A9DD9512E20B928BA867AA776217826CF6233485" &&
     Existing(file(entry))!="FC2FF52106FFF14575174E68641495D311E803752F35CAB8A0EDF287B98FD682" &&
     Existing(file(entry))!="BF4462E0009866BFAA6E9A5E66063C44C1C899B754F5DDB6E24748750CC9C3D4" &&
     Existing(file(entry))!="26ACA129C61FCF8672B4B86EC31AFAF9E1B573799678CB48FE92051F20F3D180" &&
     Existing(file(entry))!="DF255679B0935EFA77AD88DE1E66F1BBC86D09E6A4BD39CDAAC732E33A0D381A")throw new IOException("同名原生插件版本不同，已保留，请先核实来源。");
  foreach(string other in new[]{"mod","mods"}){
   var d=file(other);if(!Directory.Exists(d))continue;
   foreach(var path in Directory.EnumerateFiles(d,"VWNative*")){
    string baseName=BaseDll(Path.GetFileName(path));
    if(!baseName.EndsWith(".dll",StringComparison.OrdinalIgnoreCase))continue;
    string expected;
    if(other!=folder||!PriorNative.TryGetValue(baseName,out expected)||Existing(path)!=expected)
     throw new IOException("发现无法确认的测试插件，未做修改。请核实 "+Path.GetFileName(path));
    legacy.Add(folder+"/"+Path.GetFileName(path));
   }
   if(exists(other+"/ViceWave.dll.disabled")||exists(other+"/ViceWave.dll.off")||(other!=folder&&exists(other+"/ViceWave.dll")))
     throw new IOException("检测到另一份 ViceWave 或测试版 VWNative。请先停用测试版或核对重复入口，避免双重加载。");
  }
  p.legacy=legacy.Count>0;
  p.reset=reset||p.legacy||(!p.has&&exists("plugins/ViceWave/settings.ini"));
  p.mode=p.legacy?"卸载旧版并全新安装":p.reset?"重置字幕":p.has?"检查与修复独立版":"全新安装 v3.2.5";
  if(!full)return p;
  foreach(var n in legacy){
   p.before[n]=Existing(file(n));p.changes.Add(new Asset("S|"+n+"|-|-|0|0"));
  }
  if(p.reset)foreach(var a in Retired()){
   string prev=Existing(file(a.name));if(prev=="-")continue;
   p.changes.Add(a);p.before[a.name]=prev;
  }
  if(p.legacy){
   using(var input=new StreamReader(typeof(Manager).Assembly.GetManifestResourceStream("Retired.txt"))){
    string l;while((l=input.ReadLine())!=null){
     var parts=l.Split('|');string n=parts[0];string prev=Existing(file(n));
     if(prev=="-"||!parts.Skip(1).Contains(prev))continue;
     p.changes.Add(new Asset("S|"+n+"|-|-|0|0"));p.before[n]=prev;
    }
   }
  }
  foreach(var a in all){
   Require(Payload(a),"安装资源包含非字幕文件");
   string n=a.name;
   if(!p.reset&&n.EndsWith("/AutoDetect.on")&&(p.has||exists(n.Substring(0,n.Length-2)+"off")))continue;
   string prev=Existing(file(n));
   if(prev==a.hash)continue;
   if(!p.reset&&prev!="-"&&n=="plugins/ViceWave/settings.ini")continue;
   p.changes.Add(a);p.before[n]=prev;
  }
  p.changes=p.changes.OrderBy(x=>x.name==entry?1:0).ToList();
  if(p.changes.Count>0)Limits(p,Path.Combine(BackupRoot(dir),"20260101-010101-12345678"),Path.Combine(dir,"ViceWave-stage-1234567890abcdef"));
  return p;
 }
 static void ExtractAsset(BinaryReader r,Asset a,string path){
  r.BaseStream.Position=a.offset;byte[] buffer=new byte[65536];
  using(var f=new FileStream(path,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
   while(f.Position<a.size){
    int len=r.ReadInt32();if(len<1||len>5000000)throw new InvalidDataException("资源损坏");
    long start=f.Position;
    using(var gz=new GZipStream(new MemoryStream(r.ReadBytes(len)),CompressionMode.Decompress)){
     int k;while((k=gz.Read(buffer,0,buffer.Length))>0){f.Write(buffer,0,k);if(f.Position>a.size)throw new InvalidDataException();}
    }
    if(f.Position==start)throw new InvalidDataException();
   }
   f.Flush(true);
  }
  if(Hash(path)!=a.hash)throw new IOException("资源校验失败 "+a.name);
 }
 static string RootId(string dir){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(Encoding.UTF8.GetBytes(Path.GetFullPath(dir).TrimEnd(new[]{Path.DirectorySeparatorChar}).ToUpperInvariant()))).Replace("-","").Substring(0,20);}
 static string BackupRoot(string dir){return Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"ViceWave","Backups",RootId(dir));}
 static string Commit(Plan plan,string store,Action<int,string> show,int fault,bool simulation){
  using(var gate=new System.Threading.Mutex(false,@"Local\ViceWave11Maintenance")){
   Require(gate.WaitOne(0),"其他维护操作正在进行");
   try{return CommitLocked(plan,store,show,fault,simulation);}finally{gate.ReleaseMutex();}
  }
 }
 static string CommitLocked(Plan plan,string store,Action<int,string> show,int fault,bool simulation){
  Require(plan.changes.All(Payload),"拒绝写入第三方组件");
  Require(plan.changes.Where(a=>LegacyName(a.name)).All(a=>a.hash=="-"),"旧版仅允许卸载");
  string dir=plan.dir;var id=Guid.NewGuid().ToString("N").Substring(0,16);string backup=Path.Combine(store,DateTime.Now.ToString("yyyyMMdd-HHmmss")+"-"+id.Substring(0,8));
  if(!simulation){Quiet();CheckRunningHost(dir);}
  string stage=Path.Combine(dir,"ViceWave-stage-"+id);Limits(plan,backup,stage);
  if(!Unchanged(plan,false))throw new IOException("目录内容已变动，请重新检查。");
  Directory.CreateDirectory(backup);CheckTree(backup);
  Directory.CreateDirectory(stage);CheckTree(stage);
  var done=new List<Asset>();var dirs=new Stack<string>();
  string journal=Path.Combine(backup,"plan.txt");
  try{
   File.WriteAllLines(journal,new[]{dir,plan.mode}.Concat(plan.changes.Select(a=>a.name+"|"+plan.before[a.name]+"|"+a.hash)));
   var shortened=plan.changes.Where(a=>plan.before[a.name]!="-" && Saved(backup,a)!=Path.Combine(backup,a.name)).ToList();
   if(shortened.Count>0)File.WriteAllLines(Path.Combine(backup,"paths.txt"),shortened.Select(a=>a.name+"|short/"+Compact(a)));
   int i=0,total=plan.changes.Count;
   using(var r=new BinaryReader(typeof(Manager).Assembly.GetManifestResourceStream("Content.bin"))){
    foreach(var a in plan.changes){
     string n=a.name,target=SafePath(dir,n),old=Saved(backup,a),tmp=Path.Combine(stage,Compact(a));
     if(Existing(target)!=plan.before[n])throw new IOException("文件已变化 "+n);
     if(plan.before[n]!="-"){Directory.CreateDirectory(Path.GetDirectoryName(old));File.Copy(target,old);if(Hash(old)!=plan.before[n])throw new IOException("备份失败 "+n);}
     Directory.CreateDirectory(Path.GetDirectoryName(tmp));if(a.hash!="-"){if(a.copy==null)ExtractAsset(r,a,tmp);else {File.Copy(a.copy,tmp);Require(Hash(tmp)==a.hash,"备份校验失败");}}show(++i*65/total,"备份并校验资源");
    }
   }
   if(!simulation){Quiet();CheckRunningHost(dir);}
   if(!Unchanged(plan,true))throw new IOException("环境已变动，请重试。");
   i=0;
   foreach(var a in plan.changes){
    string n=a.name,f=SafePath(dir,n),tmp=Path.Combine(stage,Compact(a));
    if(Existing(f)!=plan.before[n])throw new IOException("文件已变化 "+n);
    var missing=new Stack<string>();for(var x=new DirectoryInfo(Path.GetDirectoryName(f));!x.Exists;x=x.Parent)missing.Push(x.FullName);
    while(missing.Count>0){var x=missing.Pop();Directory.CreateDirectory(x);dirs.Push(x);}
    if(a.hash=="-")File.Delete(f);else if(plan.before[n]=="-")File.Move(tmp,f);else File.Replace(tmp,f,null);
    done.Add(a);if(done.Count==fault)throw new IOException("模拟中断");
    if(Existing(f)!=a.hash)throw new IOException("写入校验失败 "+n);
    show(65+(++i*34/total),"写入并验证文件");
   }
   File.WriteAllText(Path.Combine(backup,"complete.txt"),"OK");return backup;
  }catch(Exception ex){
   var failed=new List<string>();done.Reverse();
   foreach(var a in done)try{
    string f=SafePath(dir,a.name);if(Existing(f)!=a.hash)throw new IOException();
    if(plan.before[a.name]=="-")File.Delete(f);else{
     string tmp=Path.Combine(stage,Compact(a));File.Copy(Saved(backup,a),tmp);
     if(Hash(tmp)!=plan.before[a.name])throw new IOException();if(a.hash=="-")File.Move(tmp,f);else File.Replace(tmp,f,null);}
    if(Existing(f)!=plan.before[a.name])throw new IOException();
   }catch{failed.Add(a.name);}
   foreach(var x in dirs)try{Directory.Delete(x,false);}catch{}
   throw new IOException(ex.Message+"\n"+(failed.Count==0?"已撤销本次写入。":"部分文件恢复失败："+String.Join(", ",failed))+"\n备份："+backup,ex);
  }finally{try{Directory.Delete(stage,true);}catch{}}
 }
}


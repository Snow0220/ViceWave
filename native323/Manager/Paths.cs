using System.Security.Cryptography;
using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Text.RegularExpressions;
sealed partial class Manager {
 static readonly string[] DuskHosts={"SESsion.exe","SESsion-znver4.exe","SESsion-znver5.exe"};
 static bool Dusk(string p){
  return DuskHosts.Any(n=>File.Exists(SafePath(p,n))) ||
   (File.Exists(SafePath(p,"SESsion-launcher.exe")) && (Directory.Exists(SafePath(p,"mods"))||Directory.Exists(SafePath(p,"mod"))));
 }
 static bool Known(string p){
  return Dusk(p)||Runners.Any(n=>File.Exists(SafePath(p,n)));
 }
 static readonly Dictionary<string,string> chosen=new Dictionary<string,string>(StringComparer.OrdinalIgnoreCase);
 static string KeyDir(string p){return Path.GetFullPath(p).TrimEnd('\\');}
 static string ModFolder(string root){
  string key=KeyDir(root),value;
  lock(chosen)if(chosen.TryGetValue(key,out value))return value;
  var dirs=new[]{"mods","mod"}.Where(x=>Directory.Exists(SafePath(root,x))).ToArray();
  if(dirs.Length>1)throw new IOException("存在多个模组目录，请直接选择启动器实际加载的 mod 或 mods。");
  return dirs.SingleOrDefault()??"mods";
 }
 static bool Eligible(string p){
  CheckTree(p);
  if(File.Exists(Path.Combine(p,"game_scarlett_master.exe"))||Path.GetPathRoot(p)==p)return false;
  if(Known(p))return true;
  return Directory.Exists(SafePath(p,ModFolder(p)))&&Directory.GetFiles(p,"*.exe").Any(f=>
   !new[]{"ViceWave.Manager.exe","罪城声浪.exe","ViceWave.exe"}.Contains(Path.GetFileName(f),StringComparer.OrdinalIgnoreCase)
   &&(File.GetAttributes(f)&FileAttributes.ReparsePoint)==0);
 }
 static string NexusCore(string path){
  string p=SafePath(path,"vodka/core");
  return Directory.Exists(p)&&Eligible(p)?p:null;
 }
 static string NearbyNexus(string exe){
  try{
   var folder=new FileInfo(exe).Directory;
   if(folder==null||folder.Parent==null||folder.Parent.Parent==null||
      !folder.Name.Equals("ViceWave",StringComparison.OrdinalIgnoreCase)||
      !folder.Parent.Name.Equals("tools",StringComparison.OrdinalIgnoreCase))return "";
   CheckTree(folder.FullName);
   var outer=folder.Parent.Parent.FullName;
   if(!LocalPath(outer)||!File.Exists(SafePath(outer,"VODKA Nexus.exe")))return "";
   var core=NexusCore(outer);
   if(core==null)return "";
   string found=ResolveInput(outer);
   return String.Equals(found.TrimEnd(Path.DirectorySeparatorChar),core,StringComparison.OrdinalIgnoreCase)?found:"";
  }catch(IOException){return "";}catch(UnauthorizedAccessException){return "";}catch(InvalidDataException){return "";}
 }
 static string ResolveInput(string raw){
  string path=(raw??"").Trim().Trim(new[]{'"'}).Trim();
  if(!LocalPath(path))throw new IOException("请粘贴完整的本地路径。");
  path=Path.GetFullPath(path);
  if(File.Exists(path)){
   CheckPath(path);
   if(!Path.GetExtension(path).Equals(".exe",StringComparison.OrdinalIgnoreCase))throw new IOException("请选择启动器 EXE 或文件夹。");
   path=Path.GetDirectoryName(path);
  }
  if(!Directory.Exists(path))throw new IOException("找不到文件夹，请检查路径。");
  CheckTree(path);
  if(File.Exists(Path.Combine(path,"game_scarlett_master.exe")))throw new IOException("不能选择游戏本体目录。");
  if(Path.GetPathRoot(path)==path)throw new IOException("请选择启动器文件夹，不能选择磁盘根目录。");
  string leaf=new DirectoryInfo(path).Name.ToLowerInvariant();
  if(leaf=="mods"||leaf=="mod"){
   var parent=Directory.GetParent(path).FullName;
   lock(chosen)chosen[KeyDir(parent)]=leaf;
   if(!Eligible(parent))throw new IOException("模组目录上一级缺少运行程序，或位于游戏本体内。");
   return KeyDir(parent)+"\\";
  }
  if(leaf=="bin"&&File.Exists(SafePath(path,"larp.exe"))){
   string outer=Directory.GetParent(path).FullName;
   if(File.Exists(SafePath(outer,"larp-launcher.exe"))&&Directory.Exists(SafePath(outer,ModFolder(outer)))&&!Directory.Exists(SafePath(path,ModFolder(path))))
    return ResolveInput(outer);
  }
  var choices=new List<string>{path};
  foreach(var n in new[]{"bin","core","vodka/core","runtime","bin/x64","x64"}){
   var c=SafePath(path,n);if(Directory.Exists(c))choices.Add(c);
  }
  foreach(string c in choices)if(Directory.Exists(c))lock(chosen)chosen.Remove(KeyDir(c));
  var hits=Detect(choices);
  var withMods=hits.Where(x=>Directory.Exists(SafePath(x,ModFolder(x)))).ToList();
  if(withMods.Count>0)hits=withMods;
  if(hits.Count!=1)throw new IOException(hits.Count==0?"未识别运行目录。请从启动器打开原生模组文件夹，直接选择 mod 或 mods。":"发现多个运行目录，请直接选择要使用的模组文件夹。");
  return hits[0];
 }
 static bool LicenseFile(Asset a){
  return !a.dep && a.name.StartsWith("plugins/ViceWave/licenses/",StringComparison.OrdinalIgnoreCase)
    && (a.name.EndsWith(".txt",StringComparison.OrdinalIgnoreCase)||a.name.EndsWith(".md",StringComparison.OrdinalIgnoreCase)||a.name.EndsWith("LICENSE",StringComparison.OrdinalIgnoreCase));
 }
 static string Compact(Asset a){using(var sha=SHA256.Create())return BitConverter.ToString(sha.ComputeHash(System.Text.Encoding.UTF8.GetBytes(a.name))).Replace("-","").Substring(0,24);}
 static bool TooLong(string path){
  return path.Length>=260||Path.GetDirectoryName(path).Length>=248;
 }
 static string Saved(string backup,Asset a){
  string f=Path.Combine(backup,a.name);
  return TooLong(f)?Path.Combine(backup,"short",Compact(a)):f;
 }
 static void Limits(Plan p,string backup,string stage){
  if(Path.DirectorySeparatorChar!='/'){
   foreach(var a in p.changes){
    if(TooLong(Path.Combine(p.dir,a.name))||TooLong(Path.Combine(stage,Compact(a))))
     throw new IOException("启动器路径太长，请改用较短的目录。涉及文件："+a.name);
    if(TooLong(Path.Combine(backup,"complete.txt"))||(p.before[a.name]!="-"&&TooLong(Saved(backup,a))))
     throw new IOException("本机备份路径太长，请检查本地应用数据目录。");
   }
  }
 }
 static string TestRoot(){
  foreach(string parent in new[]{Path.GetTempPath(),Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),Environment.GetFolderPath(Environment.SpecialFolder.UserProfile)}){
   if(String.IsNullOrWhiteSpace(parent))continue;
   string path=Path.Combine(parent,"vw"+Guid.NewGuid().ToString("N").Substring(0,14));
   if(Path.DirectorySeparatorChar!='/'&&path.Length>114)continue;
   if(Directory.Exists(path))continue;
   try{Directory.CreateDirectory(path);return path;}catch(UnauthorizedAccessException){}catch(IOException){}
  }
  throw new IOException("无法建立短路径自测目录。");
 }
 static void PathTests(){
  string root=TestRoot();
  try{
   string v=Path.Combine(root,"示例 VODKA"),g=Path.Combine(root,"lmb"),b=Path.Combine(g,"bin");
   Directory.CreateDirectory(v);Directory.CreateDirectory(b);
   foreach(var f in new[]{Path.Combine(v,"vodka.exe"),Path.Combine(v,"vodka-launcher.exe"),Path.Combine(b,"larp-cn.exe"),Path.Combine(g,"GTA6lmb启动器v1.2.3.exe")})File.WriteAllText(f,"fixture");
   Require(ResolveInput(v)==ResolveInput("\""+Path.Combine(v,"vodka-launcher.exe")+"\""),"paste");
   Require(ResolveInput(g)==ResolveInput(Path.Combine(b,"larp-cn.exe"))&&ResolveInput(Path.Combine(g,"GTA6lmb启动器v1.2.3.exe"))==ResolveInput(b),"lmb");
   foreach(string n in new[]{"beer.exe","game_scarlett_master.exe","random.exe"}){
    string f=Path.Combine(root,n);File.WriteAllText(f,"fixture");bool denied=false;try{ResolveInput(f);}catch(IOException){denied=true;}Require(denied,"unsupported");}
   string other=Path.Combine(root,"third");Directory.CreateDirectory(other);
   File.WriteAllText(Path.Combine(other,"beer.exe"),"runner");File.WriteAllText(Path.Combine(other,"vise_core.dll"),"fixture");
   Require(ResolveInput(other)==ResolveInput(Path.Combine(other,"beer.exe"))&&!Known(other),"third party");
   File.WriteAllText(Path.Combine(other,"game_scarlett_master.exe"),"game");Require(Detect(new[]{other}).Count==0,"game blocked");
   string nx=Path.Combine(root,"Nexus 中文"),vc=Path.Combine(nx,"vodka","core");
   Directory.CreateDirectory(vc);
   string wrapper=Path.Combine(nx,"VODKA Nexus.exe"),runner=Path.Combine(vc,"vodka.exe");
   File.WriteAllText(wrapper,"fixture");File.WriteAllText(runner,"fixture");
   string tools=Path.Combine(nx,"tools","ViceWave");Directory.CreateDirectory(tools);
   string managed=Path.Combine(tools,"罪城声浪.exe");
   string expected=ResolveInput(vc);
   Require(ResolveInput(nx)==expected&&ResolveInput(wrapper)==expected&&ResolveInput(Path.GetDirectoryName(vc))==expected,"Nexus missing VISE still resolves");
   File.WriteAllText(Path.Combine(vc,"vise_core.dll"),"fixture");
   Require(NearbyNexus(managed)==expected&&NearbyNexus(Path.Combine(root,"unknown.exe"))=="","Nexus local auto");
   string second=Path.Combine(nx,"bin");Directory.CreateDirectory(second);File.WriteAllText(Path.Combine(second,"larp.exe"),"fixture");
   bool ambiguous=false;try{ResolveInput(nx);}catch(IOException){ambiguous=true;}
   Require(ambiguous&&NearbyNexus(managed)=="","Nexus ambiguous");
   File.Delete(Path.Combine(second,"larp.exe"));
   foreach(string unsafeDir in new[]{nx,Path.GetDirectoryName(vc),vc}){
    string marker=Path.Combine(unsafeDir,"game_scarlett_master.exe");File.WriteAllText(marker,"fixture");
    bool blocked=false;try{ResolveInput(wrapper);}catch(IOException){blocked=true;}
    Require(blocked&&NearbyNexus(managed)=="","Nexus game blocked");File.Delete(marker);
   }
   Require(Assets().Select(Compact).Distinct().Count()==Assets().Length,"unique staging names");var a=Assets().OrderByDescending(x=>x.name.Length).First();
   string bak=Path.Combine(root,new string('x',140));
   Require(Saved(bak,a).EndsWith(Compact(a)),"short backup");
   Require(Assets().Count(x=>LicenseFile(x)&&Path.GetFileName(x.name).StartsWith("VISE-"))>=4,"licenses");
   Console.WriteLine("Path, EXE, license and short-backup tests OK");
  }finally{Directory.Delete(root,true);}
 }
}

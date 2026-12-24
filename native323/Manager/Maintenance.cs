using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Text.RegularExpressions;

sealed partial class Manager {
 static bool Owned(Asset a){
  return !a.dep && a.name!="plugins/ViceWave/settings.ini" &&
   (a.name=="mods/ViceWave.dll"||a.name=="mod/ViceWave.dll"||a.name.StartsWith("plugins/ViceWave/",StringComparison.Ordinal));
 }
 static Plan Maintenance(string dir,string mode,string source=null,bool staging=false){
  var p=Decide(dir,mode=="修复字幕",staging);
  Require(!p.legacy,"请先从首页卸载旧版并全新安装。");
  p.mode=mode;p.source=source;p.maintenance=true;
  if(mode=="修复字幕"){
   if(!p.has||p.reset)throw new IOException("请先从首页完成安装或更新。");
   p.changes.RemoveAll(a=>!Owned(a)||LicenseFile(a));
   return p;
  }
  var assets=Restorable(mode);
  if(ModFolder(dir)=="mod"){
   var a=assets["mods/ViceWave.dll"];assets.Remove(a.name);a.name="mod/ViceWave.dll";assets.Add(a.name,a);
  }
  if(mode=="卸载字幕"){
   Require(p.has,"未找到 v3.2 原生入口。");
   foreach(var a in assets.Values.OrderBy(x=>x.name=="plugins/ViceWave.asi"?0:1)){
    string h=Existing(SafePath(dir,a.name));
    if(h=="-")continue;
    if(h!=a.hash){
     if(a.name=="mods/ViceWave.dll"||a.name=="mod/ViceWave.dll"||a.name=="plugins/ViceWave/program.json")
      throw new IOException("字幕版本不同或已修改，已停止卸载。");
     p.skipped++;continue;
    }
    p.before.Add(a.name,h);a.hash="-";p.changes.Add(a);
   }
   return p;
  }
  CheckTree(source);
  Require(File.ReadAllText(SafePath(source,"complete.txt"))=="OK","备份未完成");
  var lines=File.ReadAllLines(SafePath(source,"plan.txt"));
  if(lines.Length>2&&ResetRecord(lines[1])){assets=Restorable(lines[1]);p.mode="恢复重置";}
  Require(lines.Length>2&&lines.Length<=assets.Count+2&&String.Equals(dir.TrimEnd(Path.DirectorySeparatorChar),lines[0].TrimEnd(Path.DirectorySeparatorChar),StringComparison.OrdinalIgnoreCase),"备份目录不匹配或包含共享组件");
  var map=new Dictionary<string,string>();
  string redirects=SafePath(source,"paths.txt");
  if(File.Exists(redirects))foreach(string l in File.ReadAllLines(redirects)){
   var f=l.Split('|');Require(f.Length==2&&assets.ContainsKey(f[0])&&Regex.IsMatch(f[1],@"\Ashort/[A-Za-z0-9._-]+\z"),"备份路径无效");
   map.Add(f[0],f[1]);
  }
  foreach(string l in lines.Skip(2)){
   var f=l.Split('|');
   Require(f.Length==3&&assets.ContainsKey(f[0])&&!p.before.ContainsKey(f[0]),"包含共享组件、设置或未知文件，不能整批恢复。");
   string n=f[0];var a=assets[n];
   Require(f[1]!=f[2]&&f.Skip(1).All(h=>Regex.IsMatch(h,@"\A(-|[0-9A-F]{64})\z")),"备份记录异常");
   if(Existing(SafePath(dir,n))!=f[2])throw new Conflict(n);
   if(f[1]!="-"){
    a.copy=SafePath(source,map.ContainsKey(n)?map[n]:n);
    Require(Existing(a.copy)==f[1],"备份文件缺失或已改变");
   }
   p.before.Add(n,f[2]);a.hash=f[1];p.changes.Add(a);
  }
  p.changes.Reverse();return p;
 }
 static bool Unchanged(Plan p,bool staging){
  return p.Id()==(p.maintenance?Maintenance(p.dir,p.mode,p.source,staging):Decide(p.dir,true,staging,p.reset)).Id();
 }
}

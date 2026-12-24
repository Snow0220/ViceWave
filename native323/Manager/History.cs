using System;
using System.IO;
using System.Linq;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using System.Windows;
using System.Windows.Controls;
using System.Threading.Tasks;
using System.Diagnostics;

sealed partial class Manager {
 sealed class Conflict:IOException {
  public string file;
  public Conflict(string n):base("备份后文件被修改，为保留你的更改，已停止本次恢复。\n"+n){file=n;}
 }
 sealed class Record {
  public string path,label,stamp,seal;
  public long bytes;
  public int count;
  public bool locked=true,valid;
  public List<string> files=new List<string>(),dirs=new List<string>();
 }
 static void Inventory(string dir,Record r,int depth){
  Require(depth<40,"备份层级异常");CheckTree(dir);
  foreach(var p in Directory.GetFileSystemEntries(dir)){
   CheckPath(p);
   if(Directory.Exists(p))Inventory(p,r,depth+1);
   else{r.files.Add(p);r.bytes+=new FileInfo(p).Length;}
  }
  r.dirs.Add(dir);
 }
 static List<Record> Records(string dir,string folder){
  CheckTree(folder);var list=new List<Record>();var normal=Restorable("");var resets=Restorable("重置字幕");
  string latest=null,usable=null;
  foreach(var path in Directory.GetDirectories(folder).OrderByDescending(p=>p,StringComparer.Ordinal)){
   var r=new Record{path=path};list.Add(r);
   try{
    Inventory(path,r,0);
    var id=Path.GetFileName(path);
    Require(Regex.IsMatch(id,@"\A[0-9]{8}-[0-9]{6}-[a-f0-9]{8}\z"),"名称");
    r.stamp=DateTime.ParseExact(id.Substring(0,15),"yyyyMMdd-HHmmss",System.Globalization.CultureInfo.InvariantCulture).ToString("yyyy-MM-dd HH:mm:ss");
    string plan=SafePath(path,"plan.txt"),end=SafePath(path,"complete.txt"),map=SafePath(path,"paths.txt");
    Require(File.ReadAllText(end)=="OK"&&new FileInfo(plan).Length<4194304,"未完成");
    var l=File.ReadAllLines(plan);Require(l.Length>2&&String.Equals(l[0],dir,StringComparison.OrdinalIgnoreCase),"目录");
    var assets=ResetRecord(l[1])?resets:normal;
    r.count=l.Length-2;r.label=new[]{"恢复备份","修复字幕","卸载字幕","重置字幕","恢复重置"}.Contains(l[1])?l[1]:l.Skip(2).All(x=>x.StartsWith("plugins/ViceWave/licenses/"))?"补齐许可文件":"安装或更新";
    r.valid=true;
    var expected=new HashSet<string>{plan,end};var names=new HashSet<string>();var redirects=new List<string>();
    foreach(string line in l.Skip(2)){
     var f=line.Split('|');
     Require(f.Length==3&&names.Add(f[0])&&assets.ContainsKey(f[0])&&f[1]!=f[2]&&f.Skip(1).All(h=>Regex.IsMatch(h,@"\A(-|[0-9A-F]{64})\z")),"异常或混合记录");
     if(f[1]=="-")continue;
     var a=assets[f[0]];var old=Path.GetFullPath(Saved(path,a));
     if(TooLong(Path.Combine(path,a.name)))redirects.Add(a.name+"|short/"+Compact(a));
     Require(expected.Add(old)&&Existing(old)==f[1],"数据不完整");
    }
    if(redirects.Count>0){expected.Add(map);Require(redirects.SequenceEqual(File.ReadAllLines(map)),"路径异常");}
    Require(expected.SetEquals(r.files)&&r.dirs.All(d=>expected.Any(f=>f.StartsWith(d+Path.DirectorySeparatorChar,StringComparison.Ordinal))),"存在其他文件");
    r.seal=Hash(plan)+(redirects.Count>0?Hash(map):"");
    if(latest==null)latest=r.stamp;
    r.locked=r.stamp==latest;
    // A newer completed record may itself conflict with the current installation.
    if(usable==null){
     CheckTree(dir);
     if(l.Skip(2).Select(line=>line.Split('|')).All(f=>Existing(SafePath(dir,f[0]))==f[2]))usable=r.stamp;
    }
    if(usable==r.stamp)r.locked=true;
   }catch(Exception ex){r.locked=true;System.Diagnostics.Debug.WriteLine(ex.Message);}
  }
  return list;
 }
 static void Purge(string dir,string folder,Record[] selection){
  Require(Isolated==null&&selection.Length>0,"副本模式不清理");
  using(var guard=new System.Threading.Mutex(false,@"Local\ViceWave11Maintenance")){
   Require(guard.WaitOne(0),"其他操作正在进行");
   try{
    var now=Records(dir,folder);
    foreach(var x in selection)Require(!x.locked&&now.Any(y=>!y.locked&&y.path==x.path&&y.seal==x.seal&&y.bytes==x.bytes),"备份已变化，请重新选择。");
    foreach(var x in selection){
     var y=now.Single(z=>z.path==x.path);
     foreach(var f in y.files.OrderBy(f=>Path.GetFileName(f)=="complete.txt"?0:1)){CheckTree(f);File.Delete(f);}
     foreach(var d in y.dirs){CheckTree(d);Directory.Delete(d,false);}
    }
   }finally{guard.ReleaseMutex();}
  }
 }
 sealed partial class Shell {
  void ConflictPage(string dir,Conflict e){
   Open("恢复冲突");Note("本次恢复已停止",red);Note("备份后文件被修改，为保留你的更改，已停止本次恢复。");
   Note("恢复目标");Note(dir,mint);Note("冲突文件");Note(e.file,mint);
   Note("建议先另存当前文件，再核对修改内容与备份时间。要保留现状，可直接关闭提示。");
   Note("整批恢复已取消，未覆盖任何文件。",mint);Accent("返回历史备份",History);Item("关闭",Close);
  }
  async void History(){
   if(root==""){Pick();return;}
   Open("历史备份与空间清理");string dir=root,folder=BackupRoot(dir);int id=slide;
   Note(dir,mint);if(!Directory.Exists(folder)){Note("这个目录还没有备份。");return;}
   Note("正在核对备份…");
   try{
    var rows=await Task.Run(()=>Records(dir,folder));if(closed||slide!=id||dir!=root)return;
    body.Children.Clear();Note(dir,mint);DiagnosticRow("备份占用",MB(rows.Sum(x=>x.bytes)),mint);
    if(Isolated==null&&rows.Any(x=>!x.locked))Accent("选择要清理的记录",()=>Choose(dir,rows));
    Note("点击记录查看恢复计划。最新、异常、未完成和混合记录禁止清理。");
    foreach(var x in rows.Where(z=>z.valid)){
     var rec=x;Item("",()=>Preview("恢复备份",rec.path));var b=(Button)body.Children[body.Children.Count-1];
     var panel=new StackPanel{Width=278};var row=new DockPanel();
     var count=new TextBlock{Text=x.count+" 个文件  ›"};DockPanel.SetDock(count,Dock.Right);row.Children.Add(count);row.Children.Add(new TextBlock{Text=x.label});panel.Children.Add(row);
     panel.Children.Add(new TextBlock{FontSize=13,Foreground=Ink("#C1C0DA"),Margin=new Thickness(0,6,0,0),Text=x.stamp+"   "+MB(x.bytes)+(x.locked?"  ·  保护":""),TextWrapping=TextWrapping.Wrap});b.Content=panel;
    }
    if(rows.Any(x=>!x.valid))Note("已保护 "+rows.Count(x=>!x.valid)+" 条未完成或无法读取的记录，统计可能不完整。","#FFCC78");
    Item("打开备份文件夹",()=>{CheckTree(folder);Process.Start("explorer.exe","\""+folder+"\"");});
   }catch(Exception e){if(!closed&&slide==id)Note(e.Message,red);}
  }
  void Choose(string dir,List<Record> rows){
   Open("选择清理记录");Note(dir,mint);Note("仅列出可清理的记录。默认不选。");
   var chosen=new List<Record>();var summary=new TextBlock{Foreground=Ink(mint),Text="已选 0 条",Margin=new Thickness(0,12,0,12)};Button next=null;
   foreach(var x in rows.Where(z=>!z.locked)){
    var rec=x;Switch(x.label+"   "+x.count+" 个文件\n"+x.stamp+"  "+MB(x.bytes),false,v=>{
     if(v)chosen.Add(rec);else chosen.Remove(rec);
     summary.Text="已选 "+chosen.Count+" 条 · 可释放约 "+MB(chosen.Sum(y=>y.bytes));next.IsEnabled=chosen.Count>0;
    }).FontSize=14;
   }
   body.Children.Add(summary);Accent("核对清理范围",()=>Review(dir,chosen.ToArray(),false));next=(Button)body.Children[body.Children.Count-1];next.IsEnabled=false;Item("取消",History);
  }
  void Review(string dir,Record[] items,bool final){
   Open(final?"确认永久删除？":"核对清理范围");Note(dir,mint);
   foreach(var r in items){Note(r.label+" · "+r.stamp+" · "+MB(r.bytes));Note(r.path);}
   Note("共 "+items.Length+" 条 · 可释放约 "+MB(items.Sum(r=>r.bytes)),mint);
   Note("删除后无法撤销这些操作，也可能无法按顺序恢复更早的备份。不会删除游戏文件。",red);
   Item("取消",History);
   if(!final)Accent("继续确认",()=>Review(dir,items,true));
   else{Accent("永久删除所选备份",()=>Clean(dir,items));((Button)body.Children[body.Children.Count-1]).Background=Ink(red);}
  }
  async void Clean(string dir,Record[] rows){
   if(busy||writing||dir!=root||Isolated!=null)return;
   writing=busy=true;Open("清理备份");Note("正在重新核对记录…");body.IsEnabled=false;
   try{await Task.Run(()=>Purge(dir,BackupRoot(dir),rows));Note("已清理 "+rows.Length+" 条备份。",mint);}
   catch(Exception e){Note("清理停止，部分记录可能已删除。请核对历史备份。\n"+e.Message,red);}
   finally{writing=busy=false;body.IsEnabled=true;Item("返回历史备份",History);}
  }
 }
}

using System;
using System.Diagnostics;
using System.IO;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;

sealed partial class Manager {
 const string RestartKey="VICEWAVE_RESTART_ID";
 const string R1Hash="3D5041189F84F8C9E60E2BD2A62EB59C91152E705B59725F36F09A71830F51CE";
 const string R2Hash="5D2B4B8B49CDADA8DA53A44D7197AB392C5B3956AE575E3CF595FC49298D41E2";
 static bool PendingRestart(){
  Guid id;return Guid.TryParseExact(Environment.GetEnvironmentVariable(RestartKey),"N",out id);
 }
 static string EventName(string id){return @"Local\ViceWave.Ready."+id;}
 static bool ConfirmRestart(){
  string id=Environment.GetEnvironmentVariable(RestartKey);
  Environment.SetEnvironmentVariable(RestartKey,null);
  string leaf=Environment.GetEnvironmentVariable("VICEWAVE_OLD_COPY");
  string original=Environment.GetEnvironmentVariable("VICEWAVE_OLD_HASH");
  Environment.SetEnvironmentVariable("VICEWAVE_OLD_COPY",null);
  Environment.SetEnvironmentVariable("VICEWAVE_OLD_HASH",null);
  try{using(var signal=EventWaitHandle.OpenExisting(EventName(id))){
   if(!signal.Set())return false;
   // The original Windows image can stay locked until its process exits.
   if(leaf!=null&&System.Text.RegularExpressions.Regex.IsMatch(leaf,@"\A\.vw-[0-9a-f]{32}\.bak\z")){
    string dir=Path.GetDirectoryName(typeof(Manager).Assembly.Location);
    Task.Run(()=>{
     try{
      Thread.Sleep(2500);
      CheckTree(dir);string f=SafePath(dir,leaf);
      if(File.Exists(f)&&Hash(f)==original&&System.Reflection.AssemblyName.GetAssemblyName(f).Name=="ViceWave.Manager")
       RemoveOwned(f);
     }catch(IOException){}catch(UnauthorizedAccessException){}catch(BadImageFormatException){}catch(InvalidDataException){}
    });
   }
   return true;
  }}
  catch(WaitHandleCannotBeOpenedException){return false;}
  catch(UnauthorizedAccessException){return false;}
 }
 static bool StartReplacement(string target,string root,string backup,string original){

  string id=Guid.NewGuid().ToString("N");
  using(var ready=new EventWaitHandle(false,EventResetMode.ManualReset,EventName(id))){
   var start=new ProcessStartInfo(target){UseShellExecute=false,WorkingDirectory=Path.GetDirectoryName(target)};
   start.EnvironmentVariables[RestartKey]=id;
   start.EnvironmentVariables["VICEWAVE_OLD_COPY"]=Path.GetFileName(backup);
   start.EnvironmentVariables["VICEWAVE_OLD_HASH"]=original;
   start.EnvironmentVariables["VICEWAVE_RESTART_ROOT"]=root??"";
   using(var child=Process.Start(start)){
    if(child==null)return false;
    var limit=Stopwatch.StartNew();
    while(limit.ElapsedMilliseconds<30000){
     if(ready.WaitOne(150))return !child.WaitForExit(350);
     if(child.HasExited)return false;
    }
    return false;
   }
  }
 }
 static string CheckManagerPath(string target){
  Require(LocalPath(target)&&Path.GetExtension(target).Equals(".exe",StringComparison.OrdinalIgnoreCase),"请选择本地管理器 EXE。");
  string dir=Path.GetDirectoryName(target);CheckTree(dir);CheckPath(target);
  Require(!File.Exists(Path.Combine(dir,"game_scarlett_master.exe")),"不能更新游戏本体目录中的文件。");
  return dir;
 }
 static string LegacyHash(string target){
  CheckManagerPath(target);
  string hash=Hash(target);
  Require(hash==R1Hash||hash==R2Hash,"只支持官方 Beta 2 R1 或 R2 管理器。未更改所选文件。");
  return hash;
 }
 static void RemoveOwned(string file){
  try{if(File.Exists(file)){CheckPath(file);File.Delete(file);}}
  catch(IOException){}catch(UnauthorizedAccessException){}catch(InvalidDataException){}
 }
 // File.Replace keeps the old image available to this process on Windows.
 // The only production targets are this executable or a verified R1/R2 selected in the UI.
 static void ReplaceManager(string source,string target,string expected,string original,Func<string,string,bool> start){
  string dir=CheckManagerPath(target);
  CheckManagerPath(source);
  Require(!String.Equals(target,source,StringComparison.OrdinalIgnoreCase)&&expected!=original,"当前管理器已是这个版本。");
  string token=Guid.NewGuid().ToString("N");
  string tmp=Path.Combine(dir,".vw-"+token+".tmp"),backup=Path.Combine(dir,".vw-"+token+".bak");
  Require(!TooLong(backup)&&!TooLong(tmp),"管理器所在路径过长。");
  long need=new FileInfo(source).Length+new FileInfo(target).Length+1048576;
  Require(new DriveInfo(Path.GetPathRoot(dir)).AvailableFreeSpace>=need,"请在管理器所在磁盘留出足够的更新和恢复空间。");
  bool swapped=false,created=false;
  try{
   using(var input=new FileStream(source,FileMode.Open,FileAccess.Read,FileShare.Read)){
    Require(input.Length>0&&input.Length<=Cap,"新版大小异常。");
    using(var output=new FileStream(tmp,FileMode.CreateNew,FileAccess.Write,FileShare.None)){
     created=true;input.CopyTo(output);output.Flush(true);
    }
   }
   Require(Hash(tmp)==expected,"新版文件校验失败，未替换管理器。");
   CheckManagerPath(target);
   Require(Hash(target)==original,"原管理器已经变化，请重新检查。");
   File.Replace(tmp,target,backup);swapped=true;
   Require(Hash(backup)==original,"原管理器已经变化，停止升级。");
   using(var image=new FileStream(target,FileMode.Open,FileAccess.Read,FileShare.Read)){
    Require(Digest(image)==expected,"替换后校验失败。");
    Require(start(target,backup),"新版未能正常启动。");
   }
   RemoveOwned(backup);
  }catch(Exception failure){
   if(swapped||File.Exists(backup)){
    try{
     CheckPath(backup);Require(Hash(backup)==original,"备份不匹配");
     if(!File.Exists(target))File.Move(backup,target);
     else{
      CheckManagerPath(target);
      var current=Hash(target);
      if(current==expected){
       // ReplaceFile cannot use a still-running image as its replacement.
       // Copy it on the same volume, then restore in a single atomic replace.
       File.Copy(backup,tmp,false);
       Require(Hash(tmp)==original,"恢复副本校验失败");
       File.Replace(tmp,target,null);
      }
      else Require(current==original,"目标已变化");
     }
     Require(Hash(target)==original,"恢复校验失败");RemoveOwned(backup);
    }catch(Exception recovery){
     throw new IOException("未能自动恢复，请保留备份并检查目录权限。\n"+backup+"\n"+recovery.Message,failure);
    }
    throw new IOException(failure.Message+" 已恢复原管理器。",failure);
   }
   throw;
  }finally{if(created)RemoveOwned(tmp);}
 }
 sealed partial class Shell {
  void OfferMigration(){
   Item("更新已有的 R1 / R2 管理器",()=>{
    var dialog=new Microsoft.Win32.OpenFileDialog{Title="选择原来的罪城声浪管理器",Filter="ViceWave 管理器|*.exe",CheckFileExists=true};
    if(dialog.ShowDialog(w)!=true)return;
    string target=dialog.FileName;
    CheckManagerPath(target);
    Open("更新原管理器");
    Note("仅替换下面的 R1 或 R2 管理器，保留原文件名和快捷方式。不会改动游戏、VISE 或字幕设置。");
    Note(target,mint);
    Accent("确认更新并重启",()=>ApplyManager(typeof(Manager).Assembly.Location,target,null,true));
    Item("取消",Close);
   });
  }
  async void ApplyManager(string source,string target,string expected,bool migration){
   if(busy||writing||transfer!=null||Isolated!=null)return;
   writing=busy=true;
   string selected=root;
   Open("正在更新管理器");Note("正在校验并替换文件。新版窗口正常打开后，此窗口会自动关闭。");
   try{
    await Task.Run(()=>{
     string self=typeof(Manager).Assembly.Location;
     Require(String.Equals(migration?source:target,self,StringComparison.OrdinalIgnoreCase),"管理器位置不匹配。");
     string original=migration?LegacyHash(target):Hash(target);
     ReplaceManager(source,target,migration?Hash(self):expected,original,(p,b)=>StartReplacement(p,selected,b,original));
    });
   }catch(Exception ex){
    writing=busy=false;
    Open("管理器更新未完成");Note(ex.Message,red);Item("打开所在目录",()=>Process.Start("explorer.exe","\""+Path.GetDirectoryName(target)+"\""));Item("返回首页",Close);return;
   }
   writing=busy=false;
   if(!migration)RemoveOwned(source);
   w.Close();
  }
 }
}

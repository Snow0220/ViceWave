using System;
using System.IO;
using System.Net;
using System.Diagnostics;
using System.Threading;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

sealed partial class Manager {
 sealed partial class Shell {
  Release release;bool checking,online=false;CancellationTokenSource transfer;
  string issue="",prepared="";
  string OnlineSetting(){return Path.Combine(Path.GetDirectoryName(Preferences()),"online10.txt");}
  void EnableOnline(bool enabled){
   string file=OnlineSetting();Directory.CreateDirectory(Path.GetDirectoryName(file));CheckTree(Path.GetDirectoryName(file));
   if(File.Exists(file))CheckPath(file);
   string tmp=file+"."+Guid.NewGuid().ToString("N");
   File.WriteAllText(tmp,enabled?"1":"0");
   if(File.Exists(file))File.Replace(tmp,file,null);else File.Move(tmp,file);
   online=enabled;
  }
  void StartOnline(){
   if(Isolated!=null)return;
   try{string file=OnlineSetting();if(File.Exists(file)){CheckTree(file);online=File.ReadAllText(file)=="1";}}
   catch{online=false;}
   if(online)Poll(false);
  }
  async void Poll(bool display){
   if(Isolated!=null||checking||transfer!=null)return;
   checkedOnce=true;checking=true;issue="";release=null;prepared="";
   if(display)Updates();
   try{release=await Task.Run(()=>CheckOnline());}
   catch(WebException){issue="暂时无法连接 GitHub";}
   catch(InvalidDataException e){issue=e.Message;}
   catch{issue="无法读取更新信息";}
   checking=false;if(closed)return;
   Get<Button>("Updates").Content=release==null?"在线更新":"●  发现新版本";
   if(drawer.IsVisible&&T("PanelName").Text=="在线更新")Updates();
  }
  void Accent(string label,Action act){
   Item(label,act);var b=(Button)body.Children[body.Children.Count-1];
   b.Background=Ink(mint);b.Foreground=Ink("#111222");b.FontWeight=FontWeights.Bold;
  }
  void Updates(){
   if(busy||transfer!=null)return;
   Open("在线更新");
   if(Isolated!=null){Note("隔离测试期间不联网。");return;}
   if(checking){Note("正在检查更新…");Item("返回首页",Close);return;}
   if(issue!=""){Note(issue,"#FFCC78");Note("当前版本仍可离线安装或修复字幕。");
    if(release!=null){var retry=release;Accent("重试下载",()=>Download(retry));
     if(retry.delta)Item("改用完整包 · "+MB(retry.size),()=>{
      retry.delta=false;retry.bytes=retry.size;retry.downloadHash=retry.hash;
      retry.url=retry.url.Replace("ViceWave.delta","ViceWave.Manager.exe");Download(retry);
     });
    }else Accent("重新检查",()=>Poll(true));
    Item("继续离线使用",Close);return;}
   else if(release!=null){
    var r=release;
    Note(prepared==""?"发现新版本":"新版已下载 · 校验通过",mint);
    DiagnosticRow("当前安装器","v3.2.5",mint);DiagnosticRow("目标版本",VersionLabel(r.version),mint);
    if(r.delta)DiagnosticRow("增量下载",MB(r.bytes),mint);DiagnosticRow("完整包",MB(r.size),"#CECEE3");
    Note("更新内容");Note(r.notes);
    if(prepared==""){
     Note("下载后可原地更新管理器，保留文件名和快捷方式。字幕更新仍需你确认。");
     Accent("下载更新",()=>Download(r));
    }else{
     Note("将替换当前管理器并重新打开。新版启动失败会尝试恢复旧版。");
     Note(typeof(Manager).Assembly.Location,mint);
     Accent("原地更新并重启",()=>ApplyManager(prepared,typeof(Manager).Assembly.Location,r.hash,false));
     Item("打开下载目录",()=>Process.Start("explorer.exe","\""+Path.GetDirectoryName(prepared)+"\""));
    }
    Item("稍后再说",Close);Item("重新检查",()=>Poll(true));return;
   }else if(checkedOnce)Note("已是最新版本",mint);
   Note("当前版本    v3.2.5");
   Accent("检查更新",()=>Poll(true));
   Item("返回首页",Close);
  }
  static string VersionLabel(string version){return "v"+version;}
  bool checkedOnce;
  static string MB(long size){return (size/1048576.0).ToString("0.00")+" MB";}
  async void Download(Release r){
   if(transfer!=null||busy||r!=release||Isolated!=null)return;
   issue="";var cancel=transfer=new CancellationTokenSource();var t=cancel.Token;
   Open("在线更新");Note("正在下载   "+VersionLabel(r.version),mint);
   var bar=new ProgressBar{Height=9,Foreground=Ink(mint),Maximum=r.bytes};
   body.Children.Add(bar);var info=new TextBlock{Margin=new Thickness(0,14,0,14)};body.Children.Add(info);
   Note("校验完成后，由你确认是否原地更新。");Item("取消下载",()=>cancel.Cancel());
   var watch=Stopwatch.StartNew();long last=-500;
   try{
    string folder=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"ViceWave","Updates");
    prepared=await Task.Run(()=>Prepare(r,folder,t,f=>Fetch(r.url,f,r.bytes,t,n=>{
     long ms=watch.ElapsedMilliseconds;if(ms-last<150&&n<r.bytes)return;last=ms;
     w.Dispatcher.Invoke(new Action(()=>{bar.Value=n;info.Text=(100*n/r.bytes)+"%   "+MB(n)+" / "+MB(r.bytes)+"   "+MB(n*1000/Math.Max(ms,1))+"/s";}));
    }),()=>w.Dispatcher.Invoke(new Action(()=>info.Text="正在校验并准备新版…"))));
   }catch(Exception e){if(!t.IsCancellationRequested)issue=e is InvalidDataException?e.Message:"下载失败，请检查网络与磁盘空间。";}
   finally{transfer=null;cancel.Dispose();if(!closed)Updates();}
  }
 }
}

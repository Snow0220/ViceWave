using System;
using System.Linq;
using System.IO;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Markup;
using System.Windows.Media;
using System.Windows.Media.Animation;
using System.Windows.Media.Imaging;
using System.Windows.Threading;
using F=System.Windows.Forms;
sealed partial class Manager {
 static int StartUI(bool test){return new Shell().Run(test);}
 sealed partial class Shell {
  Window w; Application app; StackPanel body; Border drawer,shade; Button first,second;
  string root="",log="",error="",remembered="",opts;bool busy,remember,auto=true,trayMode=true,writing,closed;
  Report report;Action left,right;Plan plan;int slide;F.NotifyIcon tray;DispatcherTimer timer;
  T Get<T>(string id) where T:class {return (T)w.FindName(id);}
  TextBlock T(string id){return Get<TextBlock>(id);}
  void Safe(Action a){try{a();}catch(Exception e){MessageBox.Show(w,e.Message,"ViceWave");}}
  const string AuthorUrl="https://github.com/Snow0220";
  const string ProjectUrl=AuthorUrl+"/ViceWave";
  static void OpenGitHub(string url){
   if(url!=AuthorUrl && url!=ProjectUrl && url!=ProjectUrl+"/issues")throw new InvalidOperationException();
   Process.Start(new ProcessStartInfo(url){UseShellExecute=true});
  }
  void Bind(string id,Action a){Get<Button>(id).Click+=delegate{Safe(a);};}
  static Brush Ink(string s){return (Brush)new BrushConverter().ConvertFromString(s);}
  static Stream Resource(string id){return typeof(Manager).Assembly.GetManifestResourceStream(id);}
  int result;
  public int Run(bool test){
   app=new Application();using(var f=Resource("Shell.xaml"))w=(Window)XamlReader.Load(f);
   var a=SystemParameters.WorkArea;double scale=Math.Min(1,Math.Min((a.Width-16)/720,(a.Height-16)/684));w.Width*=scale;w.Height*=scale;
   using(var f=Resource("banner.png")){
    var img=BitmapFrame.Create(f,BitmapCreateOptions.None,BitmapCacheOption.OnLoad);
    Get<Image>("Art").Source=new CroppedBitmap(img,new Int32Rect(0,62,1586,224));
   }
   body=Get<StackPanel>("Body");drawer=Get<Border>("Drawer");drawer.RenderTransform=new TranslateTransform(415,0);shade=Get<Border>("Shade");
   first=Get<Button>("Primary");second=Get<Button>("Secondary");
   Bind("Primary",()=>left());Bind("Secondary",()=>right());Bind("Select",Pick);
   Bind("GitHubProject",()=>OpenGitHub(ProjectUrl));Bind("Exit",w.Close);Bind("Mini",()=>w.WindowState=WindowState.Minimized);
   Bind("Updates",()=>{if(!checkedOnce&&!checking)Poll(true);else Updates();});Bind("More",More);Bind("Prefs",Settings);Bind("Dismiss",Close);
   Get<Grid>("TitleBar").MouseLeftButtonDown+=(o,e)=>{if(e.ButtonState==MouseButtonState.Pressed)w.DragMove();};
   shade.MouseLeftButtonDown+=delegate{Close();};
   w.PreviewKeyDown+=(o,e)=>{if(e.Key==Key.Escape){if(drawer.IsVisible)Close();e.Handled=true;}};
   w.AllowDrop=true;
   w.PreviewDragOver+=(o,e)=>{e.Effects=!busy&&!drawer.IsVisible&&e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;e.Handled=true;};
   w.PreviewDrop+=(o,e)=>{e.Handled=true;if(!busy&&!drawer.IsVisible)Safe(()=>{var files=e.Data.GetData(DataFormats.FileDrop) as string[];if(files==null||files.Length!=1)throw new IOException("请一次拖入一个启动器或文件夹。");Input(files[0]);});};
   w.PreviewKeyDown+=(o,e)=>{if(!busy&&!drawer.IsVisible&&e.Key==Key.V&&Keyboard.Modifiers==ModifierKeys.Control){e.Handled=true;Safe(()=>Input(Clipboard.GetText()));}};
   tray=new F.NotifyIcon{Text="ViceWave",Icon=System.Drawing.SystemIcons.Application};
   tray.DoubleClick+=delegate{Restore();};
   tray.ContextMenu=new F.ContextMenu(new[]{new F.MenuItem("打开",delegate{Restore();}),new F.MenuItem("退出",delegate{w.Close();})});
   w.StateChanged+=delegate{if(w.WindowState==WindowState.Minimized&&trayMode){tray.Visible=true;w.Hide();}};
   timer=new DispatcherTimer{Interval=TimeSpan.FromSeconds(3)};timer.Tick+=delegate{Status();};
   w.Closing+=(o,e)=>{if(writing)e.Cancel=true;if(transfer!=null){transfer.Cancel();e.Cancel=true;}};
   w.Closed+=delegate{closed=true;timer.Stop();tray.Visible=false;tray.ContextMenu.Dispose();tray.Dispose();};
   Home();
   w.Loaded+=async delegate{
    if(test){
     try{w.UpdateLayout();var link=Get<Button>("GitHubProject");
     if(link.ActualWidth<100||link.TranslatePoint(new Point(0,0),w).X<300||link.ToolTip.ToString()!=ProjectUrl)throw new Exception("GitHub link layout");
     Console.WriteLine("PASS GitHub link "+link.ToolTip+" width="+link.ActualWidth);
     foreach(Action page in new Action[]{Pick,Settings,More,Dependencies,Diagnosis,Details,Updates}){
      page();await Task.Delay(260);Require(drawer.IsVisible&&body.Children.Count>0,"drawer");Close();await Task.Delay(240);Require(!drawer.IsVisible,"close");}
      string temp=TestRoot();
      try{
       root=temp;File.WriteAllText(Path.Combine(temp,"vodka.exe"),"stub");
       plan=Decide(temp,false);report=Scan(temp,false);Home();
       Require(T("Heading").Text=="安装罪城声浪","missing prerequisite screen");
       File.Move(Path.Combine(temp,"vodka.exe"),Path.Combine(temp,"other.exe"));Directory.CreateDirectory(Path.Combine(temp,"mods"));
       plan=Decide(temp,false);report=Scan(temp,false);Home();Require(T("Heading").Text=="第三方启动器","third party screen");
       Diagnosis();Require(body.Children.Count>=5,"diagnostics");
       File.WriteAllText(Path.Combine(temp,"SESsion-launcher.exe"),"stub");
       plan=Decide(temp,false);report=Scan(temp,false);Home();
       Require(T("HostName").Text=="DUSK"&&!plan.third&&T("Heading").Text!="第三方启动器","DUSK screen");
      }finally{root="";plan=null;report=null;Directory.Delete(temp,true);}
      release=new Release{version="3.2.4",size=213000000,notes="界面测试",bytes=11111,delta=true};
      Updates();Require(body.Children.Count>=7,"update preview");release=null;
      ConflictPage("示例目录",new Conflict("plugins/ViceWave/Overlay68/Panel66.qml"));Require(body.Children.Count>=8,"conflict");
      var demo=new Record{path="sample",label="修复字幕",stamp="2026-12-21 11:00:00",count=2,locked=false};
      Choose("sample",new System.Collections.Generic.List<Record>{demo});Require(!((Button)body.Children[body.Children.Count-2]).IsEnabled,"none");
      ((CheckBox)body.Children[2]).IsChecked=true;Require(((Button)body.Children[body.Children.Count-2]).IsEnabled,"checked");
      Review("sample",new[]{demo},false);Review("sample",new[]{demo},true);
      issue="暂时无法连接 GitHub";Updates();Require(body.Children.Count>=4,"offline");issue="";
      Open("卸载字幕");Item("取消",More);((Button)body.Children[0]).RaiseEvent(new RoutedEventArgs(Button.ClickEvent));Require(T("PanelName").Text=="更多选项","cancel menu");Close();await Task.Delay(290);
      Require(Get<Grid>("MainPage").IsEnabled&&Get<Button>("More").IsEnabled&&!drawer.IsVisible,"cancel navigation");
      Home();Require(first.IsEnabled,"home");
     }catch(Exception e){result=1;Console.Error.WriteLine(e);}finally{w.Close();}return;
    }
    try{Init();}catch(Exception ex){if(PendingRestart()){result=1;w.Close();return;}MessageBox.Show(w,ex.Message,"ViceWave");}
    timer.Start();
    if(PendingRestart())await w.Dispatcher.InvokeAsync(new Action(()=>{
     if(!ConfirmRestart()){result=1;w.Close();return;}StartOnline();
    }),DispatcherPriority.ApplicationIdle);
    else StartOnline();
   };
   app.Run(w);return result;
  }
  void Restore(){w.Show();w.WindowState=WindowState.Normal;w.Activate();tray.Visible=false;}
  void Init(){
   if(Isolated!=null){root=Isolated;ScanNow();return;}
   opts=Path.Combine(Path.GetDirectoryName(Preferences()),"options7.txt");
   if(File.Exists(opts)){CheckTree(opts);var lines=File.ReadAllLines(opts);trayMode=bool.Parse(lines[0]);auto=bool.Parse(lines[1]);}
   remembered=LoadFrom(Preferences());remember=remembered!="";
   string handoff=Environment.GetEnvironmentVariable("VICEWAVE_RESTART_ROOT");
   Environment.SetEnvironmentVariable("VICEWAVE_RESTART_ROOT",null);
   if(PendingRestart()&&!String.IsNullOrEmpty(handoff)&&Detect(new[]{handoff}).Count==1){
    root=handoff;if(auto)ScanNow();else Home();return;
   }
   if(!remember){
    root=NearbyNexus(typeof(Manager).Assembly.Location);
    if(root!=""){if(auto)ScanNow();else Home();}
   }
   if(remember){if(Detect(new[]{remembered}).Count==1){root=remembered;if(auto)ScanNow();else Home();}else{error="上次的目录不可用，请重新选择。";Home();}return;}
  }
  void Status(){
   if(writing){T("Status").Text="●   操作中，请勿退出";return;}
   string s=root!=""&&!Known(root)?"第三方启动器 · 未验证":"游戏未启动";
   try{foreach(string n in Runners)foreach(var proc in Process.GetProcessesByName(Path.GetFileNameWithoutExtension(n)))using(proc){s="检测到游戏进程";}}
   catch{s="进程状态未知";}
   T("Status").Text="●   "+s+(Isolated!=null?"  ·  隔离测试":"");
  }
  void Input(string path){if(Isolated==null&&!busy&&!String.IsNullOrWhiteSpace(path))Use(ResolveInput(path));}
  void Pick(){
   if(busy)return;Open("选择启动器");
   Note("粘贴文件夹或启动器路径，按回车确认。也可以直接拖到首页。");
   var input=new TextBox{Text=root,Foreground=Brushes.White,Background=Ink("#26263F"),BorderBrush=Ink("#75718B"),Padding=new Thickness(9),Margin=new Thickness(0,6,8,9)};
   body.Children.Add(input);System.Windows.Automation.AutomationProperties.SetAutomationId(input,"LauncherPath");
   input.KeyDown+=(o,e)=>{if(e.Key==Key.Enter){e.Handled=true;Safe(()=>Input(input.Text));}};
   Item("使用此路径",()=>Input(input.Text));
   Item("选择文件夹",()=>Input(Browse(w)));
   Item("选择启动器 EXE",()=>{var d=new Microsoft.Win32.OpenFileDialog{Title="选择启动器",Filter="启动器|*.exe",CheckFileExists=true};if(d.ShowDialog(w)==true)Input(d.FileName);});
   Note("可选启动器目录、运行程序或 mod / mods 文件夹。");
   Item("原生模组与 VISE",Dependencies);
   input.Focus();input.SelectAll();
  }
  void Dependencies(){
   Open("原生模组与 VISE");
   Note("请在启动器中开启原生模组和 ViceWave.dll。",mint);
   Note("选择运行目录、启动器程序，或直接选择 mod / mods 文件夹。需要支持加载原生 DLL 的运行环境。");
   Note("使用整合包时先停用自带的旧版字幕组件。保留 VISE 不影响安装，其他插件可能仍需要它。");
   Note("若不再需要 VISE，先关闭依赖它的组件，再通过原安装工具卸载。请勿删除整个 plugins 目录。");
   if(root!="")Accent("重新检查",()=>{Close();ScanNow();});
   if(Isolated==null)Item("选择启动器",Pick);
   Item("返回首页",Close);
  }
  void Use(string path){if(Isolated!=null)return;if(remember)SaveTo(Preferences(),path);root=path;Close();ScanNow();}
  async void ScanNow(){
   if(busy||root=="")return;
   busy=true;plan=null;report=null;log=error="";Home();
   try{report=await Task.Run(()=>Scan(root,false));plan=await Task.Run(()=>Decide(root,true));}catch(Exception e){error=e.Message;}
   finally{busy=false;if(!closed)Home();}
  }
  void Card(string symbol,string title,string hint,string button,Action act,string alt,Action other,bool warn=false){
   T("Glyph").Text=symbol;T("Glyph").Foreground=Ink(warn?"#FFBF54":"#7AF1CF");
   T("Heading").Text=title;T("Hint").Text=hint;
   first.Content=button;left=act;first.IsEnabled=act!=null;second.Content=alt;right=other;second.Visibility=other==null?Visibility.Collapsed:Visibility.Visible;
   Get<ProgressBar>("Progress").Visibility=Visibility.Collapsed;
   Get<Grid>("Card").BeginAnimation(UIElement.OpacityProperty,new DoubleAnimation(.25,1,TimeSpan.FromMilliseconds(175)));
  }
  void Home(){
   Status();
   T("HostName").Text=root==""?"启动器":Dusk(root)?"DUSK":File.Exists(Path.Combine(root,"vodka.exe"))?"VODKA":Known(root)?"GTA6lmb":"第三方";
   T("Dir").Text=root==""?"尚未选择":root.Length>36?root.Substring(0,9)+"…"+root.Substring(root.Length-24):root;T("Dir").ToolTip=root;
   foreach(var id in new[]{"More","Select","Prefs","Updates"})Get<Button>(id).IsEnabled=!busy&&(id=="More"||Isolated==null);
   if(busy)Card("\uE895","正在检查","正在核对字幕和加载文件。","检查中…",null,"",null);
   else if(root=="")Card("\uE8B7","选择启动器目录",error!=""?error:"请选择启动器运行目录。也可选择 mod 或 mods。","选择目录",Pick,"",null);
   else if(report==null)Card("\uE9D9","检查字幕文件",error==""?"已记住上次选择的启动器。":"未能读取目录，请检查权限或更换目录。","开始检查",ScanNow,"",null);
   else if(plan==null)Card("\uE7BA","暂不能安装","目录或已有组件需要确认，未做修改。","查看原因",Reason,"重新检查",ScanNow,true);
   else if(plan.reset)Card("\uE7BA",plan.legacy?"检测到旧版字幕":"发现已有配置","安装 v3.2.4 将先备份旧文件，使用默认配置。","查看全新安装方案",Confirm,"运行诊断",Diagnosis,true);
   else if(plan.has&&!plan.changes.Any(x=>!LicenseFile(x)))
    Card("\uE73E","字幕已安装",plan.third?"第三方启动器未验证，游戏内加载待确认。":"字幕文件完整。游戏内加载待验证。","重新检查",ScanNow,"运行诊断",Diagnosis);
   else if(plan.third)Card("\uE7BA","第三方启动器",plan.mode,"查看字幕方案",Confirm,"运行诊断",Diagnosis,true);
   else if(!plan.has)Card("\uE896","安装罪城声浪","包含简体与繁体字幕。","一键安装字幕",Confirm,"运行诊断",Diagnosis);
   else Card("\uE7BA","字幕文件需要更新或修复","保留已有语言、布局和快捷键。","更新或修复字幕",Confirm,"运行诊断",Diagnosis);
  }
  void Reason(){Open("操作未完成");Note(error);Item("运行诊断",Diagnosis);}
  static string Category(Asset a){
   if(LicenseFile(a))return "许可文件";

   if(new[]{".vsc",".vsmd",".vspd","catalog.json"}.Any(n=>a.name.EndsWith(n,StringComparison.OrdinalIgnoreCase)))return "字幕数据";
   return "字幕组件";
  }
  async void ResetPage(){
   if(root==""){Pick();return;}
   string dir=root;Open("重置字幕");int id=slide;Note("正在核对字幕文件…");
   try{
    var resetPlan=await Task.Run(()=>Decide(dir,true,false,true));
    if(closed||id!=slide||root!=dir)return;
    if(resetPlan.changes.Count==0){body.Children.Clear();Note("字幕和配置已与安装包默认值一致。",mint);Item("返回",More);return;}
    ConfirmPlan(resetPlan);
   }catch(Exception e){if(!closed&&id==slide){body.Children.Clear();Note(e.Message,red);Item("返回",More);}}
  }
  void Confirm(){ConfirmPlan(plan);}
  void ConfirmPlan(Plan plan){
   if(busy||plan==null)return;
   Quiet();Open(plan.reset?"确认全新安装":"确认安装");Note(root,"#76EECB");Note(plan.OnlyLicenses?"补齐许可文件":plan.mode);
   if(plan.legacy)Note("已识别旧字幕入口，确认后将先备份、卸载，再安装独立版。",red);
   if(plan.reset){
    Note("语言、布局、颜色、快捷键和自动识别将恢复出厂设置，旧配置不会沿用。",red);
    Note("只替换清单中有差异的字幕文件，移除已识别的旧标记。其他文件原样保留。");
    foreach(var a in plan.changes.Where(x=>x.hash=="-"||x.name.EndsWith("settings.ini")))Note(a.name,"#FFCF74");
   }
   Note("将处理 "+plan.changes.Count+" 个文件，其中 "+plan.before.Values.Count(x=>x!="-")+" 个已有文件会先备份。");
   Note(String.Join("  ·  ",plan.changes.GroupBy(Category).Select(g=>g.Key+" "+g.Count())));
   if(plan.OnlyLicenses)Note("仅更新许可文件，不更换字幕或加载组件。");
   else Note("包含简体与繁体字幕。退出游戏和启动器后再继续。");
   Note("原生入口  "+ModFolder(root)+@"\ViceWave.dll",mint);
   Note("退出游戏和启动器。若启动器自带旧版字幕组件，请先将它关闭。VISE 与其他模组保持原样。");
   Note("备份位置："+BackupRoot(root));
   CheckBox ack=null;
   if(plan.third){Note("此启动器尚未验证。请确认所选目录支持加载原生 DLL，并已退出启动器。","#FFCF74");ack=Switch("我已核对目录并了解风险",false,v=>{});}
   Item(plan.reset?"备份并全新安装":"确认并开始",()=>{this.plan=plan;InstallNow();});var start=(Button)body.Children[body.Children.Count-1];
   if(ack!=null){start.IsEnabled=false;ack.Checked+=delegate{start.IsEnabled=true;};ack.Unchecked+=delegate{start.IsEnabled=false;};}
   Item("取消",Close);
  }
  async void InstallNow(){
   if(busy||plan==null)return;
   var current=plan;body.IsEnabled=false;Close();writing=busy=true;Home();
   Card("\uE896",current.maintenance?current.mode:"准备安装","正在确认文件状态…","请勿关闭窗口",null,"",null);
   var bar=Get<ProgressBar>("Progress");bar.Value=0;bar.Visibility=Visibility.Visible;
   Conflict conflict=null;string backup="",problem="";int last=-1;
   try{
    backup=await Task.Run(()=>Commit(current,BackupRoot(current.dir),(percent,text)=>{
     if(percent!=last){last=percent;w.Dispatcher.Invoke(new Action(()=>{bar.Value=percent;T("Hint").Text=text+"    "+percent+"%";}));}
    },0,false));
   }catch(Exception e){problem=e.Message;conflict=e as Conflict;}
   writing=busy=false;body.IsEnabled=true;plan=null;report=null;log="";error=problem;Status();
   foreach(var id in new[]{"More","Select","Prefs","Updates"})Get<Button>(id).IsEnabled=id=="More"||Isolated==null;
   if(conflict!=null){Home();ConflictPage(current.dir,conflict);return;}
   if(problem!=""){Card("\uE7BA","操作未完成","请查看原因和恢复状态，确认后重新检查。","查看原因",Reason,"重新检查",ScanNow,true);return;}
   bar.Value=100;
   if(current.reset&&!current.maintenance){Card("\uE73E","安装完成","原有文件已备份。请开启原生模组和 ViceWave.dll。","完成",ScanNow,"历史备份",History);return;}
   if(current.maintenance||current.OnlyLicenses){
    Card("\uE73E",current.maintenance?(current.mode=="卸载字幕"?"字幕已卸载":current.mode=="修复字幕"?"字幕已修复":"备份已恢复"):"许可文件已更新","已核对 "+current.changes.Count+" 个文件，加载方式未变。","完成",ScanNow,"历史备份",History);return;
   }
   Card("\uE73E",current.OnlyLicenses?"许可文件已更新":"安装完成","文件已校验。请开启原生模组和 ViceWave.dll，进入游戏按 F1 验证。","完成",ScanNow,"备份位置",()=>{Open("备份位置");Note(backup);});
  }
  void Open(string title){
   Get<ScrollViewer>("DrawerScroll").ScrollToTop();T("PanelName").Text=title;body.Children.Clear();slide++;
   if(drawer.IsVisible){((TranslateTransform)drawer.RenderTransform).BeginAnimation(TranslateTransform.XProperty,null);((TranslateTransform)drawer.RenderTransform).X=0;return;}
   shade.Visibility=drawer.Visibility=Visibility.Visible;Get<Grid>("MainPage").IsEnabled=false;
   var tr=(TranslateTransform)drawer.RenderTransform;
   tr.BeginAnimation(TranslateTransform.XProperty,new DoubleAnimation(415,0,TimeSpan.FromMilliseconds(220)){EasingFunction=new CubicEase{EasingMode=EasingMode.EaseOut}});
   Get<Button>("Dismiss").Focus();
  }
  void Close(){if(writing)return;if(transfer!=null){transfer.Cancel();return;}
   if(!drawer.IsVisible)return;T("PanelName").Text="";int id=++slide;
   var anim=new DoubleAnimation(415,TimeSpan.FromMilliseconds(195));
   anim.Completed+=delegate{if(id==slide){T("PanelName").Text="";drawer.Visibility=shade.Visibility=Visibility.Collapsed;body.Children.Clear();Get<Grid>("MainPage").IsEnabled=true;if(!busy)Get<Button>("More").IsEnabled=true;first.Focus();}};
   ((TranslateTransform)drawer.RenderTransform).BeginAnimation(TranslateTransform.XProperty,anim);
  }
  void Note(string text,string color="#CECEE3"){body.Children.Add(new TextBlock{Text=text,TextWrapping=TextWrapping.Wrap,Foreground=Ink(color),Margin=new Thickness(2,9,9,10),LineHeight=25});}
  void Item(string title,Action a){
   var b=new Button{Content=new TextBlock{Text=title,TextWrapping=TextWrapping.Wrap},Background=Ink("#252541"),Margin=new Thickness(0,5,8,5),Padding=new Thickness(12,14,12,14)};
   b.Click+=delegate{Safe(a);};body.Children.Add(b);
  }
  void More(){
   Open("更多选项");MenuRow("\uE946","原生模组与 VISE",Dependencies);MenuRow("\uE72C","重新检查",()=>{Close();if(root=="")Pick();else ScanNow();});MenuRow("\uE9D9","运行诊断",Diagnosis);
   MenuRow("\uE90F","修复字幕",()=>Preview("修复字幕"));MenuRow("\uE81C","历史备份",History);MenuRow("\uE777","重置字幕与配置",ResetPage);
   MenuRow("\uE74D","卸载字幕",()=>Preview("卸载字幕"));
   MenuRow("\uE946","关于罪城声浪",()=>{Open("关于");Note("ViceWave · 罪城声浪 v3.2.4 正式版");Item("作者  @Snow0220  ↗",()=>OpenGitHub(AuthorUrl));Item("项目主页  github.com/Snow0220/ViceWave  ↗",()=>OpenGitHub(ProjectUrl));Item("反馈问题  ↗",()=>OpenGitHub(ProjectUrl+"/issues"));Note("简繁字幕已包含在安装器内。游戏内默认按 F1 打开设置，F2 查看帮助。");Note("独立版无需 VISE。支持识别 DUSK、VODKA 和 GTA6lmb，实际加载取决于启动器的原生模组功能。");});
  }
  void DiagnosticRow(string key,string value,string color){
   var line=new DockPanel{Margin=new Thickness(2,12,10,12)};
   var v=new TextBlock{Text=value,Foreground=Ink(color)};DockPanel.SetDock(v,Dock.Right);line.Children.Add(v);
   line.Children.Add(new TextBlock{Text=key});body.Children.Add(line);
   body.Children.Add(new Border{Background=Ink("#38384C"),Height=1});
  }
  void Diagnosis(){
   Open("运行诊断");if(report==null)Note("请先在首页检查目录。");
   else{
    bool ok=plan!=null&&plan.has&&!plan.changes.Any(x=>!x.dep&&!LicenseFile(x));
    DiagnosticRow("独立版文件",ok?"已校验":"需核对",ok?mint:"#FFCC78");
    DiagnosticRow("游戏内加载","待实机验证","#FFCC78");
    Note(report.Overview);if(plan!=null&&plan.legacy)Note("发现旧版字幕入口，安装前将备份并卸载。");
    if(plan!=null&&plan.OnlyLicenses)Item("补齐许可文件",Confirm);
    Item("导出报告",Export);
   }
   Item("技术详情",Details);Item("读取日志摘要",Logs);if(log!="")Note(log);
  }
  void Details(){Open("技术详情");if(report==null){Note(error==""?"请先检查目录。":error);return;}
   Note(report.Summary);foreach(var row in report.Rows)Note(row.Name+"\n"+row.State+"   "+row.Detail,row.Attention?"#FFCC78":"#CBCBE3");}
  void Logs(){var d=new Microsoft.Win32.OpenFileDialog{Filter="日志|*.log;*.txt"};if(d.ShowDialog(w)==true){log=ReadLog(d.FileName);Diagnosis();}}
  void Export(){var d=new Microsoft.Win32.SaveFileDialog{FileName="ViceWave-"+DateTime.Now.ToString("yyyyMMdd-HHmmss")+".txt",Filter="本地报告|*.txt"};
   if(d.ShowDialog(w)==true){using(var f=new StreamWriter(new FileStream(d.FileName,FileMode.CreateNew,FileAccess.Write))) {
    f.WriteLine("ViceWave v3.2.4 · 游戏内显示未验证");f.WriteLine(Known(root)?"启动器已识别":"第三方启动器 · 兼容性未验证");f.WriteLine("独立版无需 VISE，游戏内加载待验证。");f.WriteLine(report.Overview);f.WriteLine(report.Summary);foreach(var r in report.Rows)f.WriteLine(r.Name+"  "+r.State);f.WriteLine(log);}
    Note("报告已保存，未上传。");}}
  CheckBox Switch(string title,bool on,Action<bool> set){
   var c=new CheckBox{Content=title,IsChecked=on};bool changing=false;RoutedEventHandler update=delegate{if(changing)return;try{set(c.IsChecked==true);}catch(Exception e){changing=true;c.IsChecked=!c.IsChecked;changing=false;MessageBox.Show(w,e.Message);}};c.Checked+=update;c.Unchecked+=update;body.Children.Add(c);return c;
  }
  void Save(bool t,bool a){
   string dir=Path.GetDirectoryName(opts);Directory.CreateDirectory(dir);CheckTree(dir);
   string tmp=opts+"."+Guid.NewGuid().ToString("N");try{
   File.WriteAllLines(tmp,new[]{t.ToString(),a.ToString()});
   if(File.Exists(opts)){CheckPath(opts);File.Replace(tmp,opts,null);}else File.Move(tmp,opts);
   auto=a;trayMode=t;}finally{if(File.Exists(tmp))File.Delete(tmp);}
  }
  void Settings(){
   Open("设置");
   var rem=Switch("记住启动器目录",remember,v=>{SaveTo(Preferences(),v?root:"");remember=v;Settings();});rem.IsEnabled=root!=""||remember;
   Switch("启动时检查本地文件",remember&&auto,v=>Save(trayMode,v)).IsEnabled=remember;
   Switch("启动时检查在线更新",online,EnableOnline);
   Switch("最小化到托盘",trayMode,v=>Save(v,auto));
   Note(root==""?"请先选择启动器目录。":remember?"设置自动保存在本机。":"开启目录记忆后，可设置启动时检查本地文件。");
   Note("字幕语言与界面语言可在游戏设置中分别切换，默认按 F1 打开。");
  }
 }
}


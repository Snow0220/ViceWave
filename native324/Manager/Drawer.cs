using System;
using System.IO;
using System.Linq;
using System.Diagnostics;
using System.Threading.Tasks;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Media;

sealed partial class Manager {
 sealed partial class Shell {
  const string mint="#78F5CF",red="#FF797D";
  void MenuRow(string glyph,string label,Action action){
   var row=new DockPanel{Width=304};
   var color=Ink(label=="卸载字幕"?red:"#FAF9FF");
   row.Children.Add(new TextBlock{FontFamily=new FontFamily("Segoe MDL2 Assets"),Text=glyph,Foreground=color,Width=38,FontSize=20,VerticalAlignment=VerticalAlignment.Center});
   var arrow=new TextBlock{Text="›",FontSize=21};DockPanel.SetDock(arrow,Dock.Right);row.Children.Add(arrow);
   row.Children.Add(new TextBlock{Text=label,Foreground=color,VerticalAlignment=VerticalAlignment.Center});
   var b=new Button{Content=row,Padding=new Thickness(6,14,6,14)};
   b.Click+=delegate{Safe(action);};
   body.Children.Add(b);body.Children.Add(new Border{Height=1,Background=Ink("#33334B")});
  }
  async void Preview(string mode,string source=null){
   if(root==""){Pick();return;}
   bool restore=source!=null,remove=mode=="卸载字幕";
   Open(restore?"确认恢复":mode);int token=slide;string dir=root;
   Note("正在核对文件…");
   try{
    var p=await Task.Run(()=>Maintenance(dir,mode,source));
    if(closed||token!=slide)return;
    body.Children.Clear();Note(dir,mint);
    int total=p.changes.Count;
    if(total==0){Note(remove?"没有可安全移除的字幕文件。":"没有需要修复的字幕文件。");Item("返回",More);return;}
    int drops=p.changes.Count(a=>a.hash=="-"),adds=p.before.Count(k=>k.Value=="-"&&p.changes.Any(a=>a.name==k.Key));
    body.Children.Add(new TextBlock{FontSize=19,FontWeight=FontWeights.Bold,TextWrapping=TextWrapping.Wrap,Margin=new Thickness(2,10,0,12),Foreground=Ink(remove?red:"#FAFAFF"),
     Text=remove?"移除 ViceWave 字幕？":restore?"撤销这次操作？":"发现 "+total+" 个文件需要修复"});
    if(restore){
     Note(DateTime.ParseExact(Path.GetFileName(source).Substring(0,15),"yyyyMMdd-HHmmss",System.Globalization.CultureInfo.InvariantCulture).ToString("yyyy-MM-dd  HH:mm:ss"));
     Note("还原旧文件    "+(total-drops)+" 个\n移除当次新增文件    "+drops+" 个");
     Note("仅恢复你信任的本机备份。");
    }else if(remove){
     Note("移除 "+total+" 个已确认的字幕文件。"+(p.skipped>0?"保留 "+p.skipped+" 个有变化的文件。":""));
     Note("✓  保留历史备份",mint);
    }else Note("缺失文件    "+adds+" 个\n内容不同    "+(total-adds)+" 个");
    if(p.mode=="恢复重置")Note("将还原这次重置涉及的旧文件及设置。VISE 与其他模组不变。","#FFCC78");
    else Note("✓  保留个人设置\n✓  保留 VISE 和其他模组",mint);
    Note("操作前会自动备份当前文件。");
    Item(remove?"确认卸载":restore?"确认恢复":"开始修复",()=>{if(dir!=root||busy)return;plan=p;InstallNow();});
    var b=(Button)body.Children[body.Children.Count-1];b.Background=Ink(remove?red:mint);b.Foreground=Ink("#101220");b.FontWeight=FontWeights.Bold;
    Item("取消",restore?(Action)History:More);
   }catch(Conflict e){if(!closed&&token==slide)ConflictPage(dir,e);}catch(Exception e){if(!closed&&token==slide){body.Children.Clear();Note(e.Message,"#FFCC78");Item("返回",restore?(Action)History:More);}}
  }
 }
}

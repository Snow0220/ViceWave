import sys,os,math,random,traceback
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
import install as core
from PySide6.QtCore import Qt,QRectF,QPointF,QThread,Signal,QTimer,QSize
from PySide6.QtGui import QPainter,QColor,QPen,QPolygonF,QLinearGradient,QFont,QIcon,QPixmap,QFontDatabase
from PySide6.QtWidgets import QApplication,QWidget,QPushButton,QLabel,QLineEdit,QFileDialog,QCheckBox,QProgressBar,QInputDialog
def logo(p,x,y,s):
    p.save();p.translate(x,y);p.scale(s,s)
    for col,pts in [('#ff94c3',[(2,6),(10,24),(20,3)]),('#85efdb',[(19,14),(24,25),(30,10),(36,22),(44,5)])]:
        p.setPen(QPen(QColor(col),3.4,Qt.SolidLine,Qt.RoundCap,Qt.RoundJoin))
        p.drawPolyline(QPolygonF([QPointF(*pt) for pt in pts]))
    p.restore()
def icon():
    b=QPixmap(128,128);b.fill(QColor('#131625'))
    p=QPainter(b);p.setRenderHint(QPainter.Antialiasing);logo(p,9,30,2.4);p.end()
    return b
def art(p):
    p.setRenderHint(QPainter.Antialiasing)
    grad=QLinearGradient(445,0,696,195)
    for n,c in [(0,'#141525'),(.52,'#392545'),(.85,'#ab4973'),(1,'#21223d')]:grad.setColorAt(n,QColor(c))
    p.fillRect(0,0,824,188,grad)
    r=random.Random(3)
    for _ in range(66):
        p.fillRect(r.randint(400,813),r.randint(7,110),1,1,QColor('#87fff2ee'))
    p.setPen(Qt.NoPen)
    g=QLinearGradient(0,28,0,162);g.setColorAt(0,QColor('#ffe1ad'));g.setColorAt(1,QColor('#ff538c'))
    p.setBrush(g);p.drawEllipse(QRectF(554,28,144,144))
    for k in range(7):p.fillRect(550,86+k*10,154,2+k//2,QColor('#a64365'))
    for layer,color in enumerate(['#472b51','#201d38','#111423']):
        x=380
        while x<830:
            w=r.randrange(13,33);h=r.randint(12,61)-layer*7+int(abs(x-615)*.15)
            y=168-h
            p.fillRect(x,y,w,h,QColor(color))
            if r.random()<.25:p.fillRect(x+4,y-10,2,11,QColor(color))
            for j in range(y+6,160,6):
                for i in range(x+3,x+w-2,5):
                    if r.random()<.19:p.fillRect(i,j,2,2,QColor(r.choice(['#87e4d9','#de749d','#ffbe91'])))
            x+=w+1
    p.fillRect(0,163,824,25,QColor('#191931'))
    for _ in range(170):
        x=r.randint(419,816)
        p.fillRect(x,r.randint(164,187),r.randint(2,28),1,QColor('#96fa87ad' if abs(x-620)<60 else '#4269c7cd'))
    def palm(x,y,s,mirror):
        p.save();p.translate(x,y);p.scale(mirror*s,s)
        ink=QColor('#101222')
        p.setPen(QPen(ink,6));p.drawLine(0,0,12,58);p.drawLine(12,58,18,152)
        for a in [-3.6,-3.1,-2.6,-2,-1.3,-.6,-.18,.28,.82,2.12]:
            for i in range(38):
                t=i/38
                xx=t*math.cos(a)*80; yy=t*math.sin(a)*61+38*t*t
                p.setPen(QPen(ink,2.3))
                p.drawLine(QPointF(xx,yy),QPointF(xx+math.cos(a)*5,yy+2+math.sin(t*3.14)*(10+r.random()*9)))
        p.restore()
    palm(761,54,.98,1);palm(478,92,.66,-1)
    g=QLinearGradient(272,0,536,0);g.setColorAt(0,QColor('#141525'));g.setColorAt(1,QColor('#00141525'))
    p.fillRect(0,0,536,188,g)
    logo(p,38,49,1.68)
    p.setPen(QColor('#fff6fc'));f=QFont('Segoe UI');f.setPixelSize(45);f.setBold(True);p.setFont(f);p.drawText(130,91,'ViceWave')
    for i in range(58):
        h=int((.5+.5*math.sin(i*.59))*r.randint(3,17)+2)
        p.fillRect(212+i*3,124-h//2,2,h,QColor('#fc99bd' if i<26 else '#7ddacb'))
GAME='game_scarlett_master.exe'
class Choices(ValueError):
    def __init__(self,paths):
        self.paths=sorted(paths,key=lambda p:str(p).casefold())
        super().__init__('发现多个游戏目录，请选择平时使用的版本。')

def resolve(text,choose=None):
    if not text.strip():raise ValueError('请先选择启动器、游戏程序或所在文件夹。')
    p=Path(text.strip().strip('"'))
    if p.is_file():p=p.parent
    if not p.is_dir():raise ValueError('找不到该位置，请重新选择游戏目录。')
    p=p.resolve()
    if p.name.lower()=='plugins':p=p.parent
    def valid(d,name):
        f=d/name
        return f.is_file() and not f.is_symlink()
    def allowed(d):
        return not (d.is_symlink() or getattr(d,'is_junction',lambda:False)() or
            d.name.casefold() in {'plugins','windows','node_modules','$recycle.bin','system volume information','.git','appdata'} or
            d.name.lower().startswith(('vicewave-backup','vicesub-','stage-')))
    def scan(start,depth,exclude=None):
        queue=[(start,0)]
        found=set()
        for d,level in queue:
            if valid(d,GAME):
                found.add(d)
                continue
            if level>=depth:continue
            try:
                with os.scandir(d) as entries:
                    for e in entries:
                        if not e.is_dir(follow_symlinks=False):continue
                        child=Path(e.path)
                        if child==exclude or not allowed(child):continue
                        if len(queue)>=600:raise ValueError('目录范围太大，请选更具体的游戏文件夹或直接选择 '+GAME)
                        queue.append((child,level+1))
            except OSError:continue
        return found
    if valid(p,GAME):return p
    if p.parent==p:raise ValueError('请选择游戏所在的文件夹，或直接选择 '+GAME)
    found=scan(p,5)
    if not found:
        cores=[d for d in (p,p/'bin') if allowed(d) and valid(d,'vise_core.dll')]
        if cores:found=set(cores)
    nearby=False
    if not found and p.parent!=p.parent.parent and p.parent!=Path.home() and p.parent.name.lower() not in ('users','program files','program files (x86)','windows'):
        found=scan(p.parent,4,p)
        nearby=True
    if not found:raise ValueError('未找到游戏。请点「选择游戏本体」，选择 '+GAME+'，无需创建 bin 文件夹。')
    if len(found)==1 and not nearby:return next(iter(found))
    options=Choices(found)
    if not choose:raise options
    selected=choose(options.paths,nearby)
    if selected not in found:raise ValueError('未选择游戏版本，请重新选择游戏本体。')
    return selected

class Job(QThread):
    result=Signal(bool,str)
    def run(self):
        try:
            if core.previous(self.d)!=self.old:raise ValueError('原安装发生变化，请返回重新检查。')
            if self.back:out=core.restore(self.d)
            else:
                if self.changes and core.identify(self.d)[0]!=self.changes:raise ValueError('依赖已变化，请重新检查。')
                q=core.DATA/'ViceWave/Overlay68'
                if os.name=='nt':core.subprocess.run([str(q/'runtime/ViceWave.exe'),'-I','-B','overlay.py','--check'],cwd=q,timeout=45,check=True)
                out=core.install(self.d,self.changes,self.old)
            self.result.emit(True,str(out))
        except Exception as e:
            core.errorlog()
            self.result.emit(False,str(e))
class Window(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle('ViceWave · 罪城声浪   V2.0')
        self.setWindowFlags(Qt.Window|Qt.FramelessWindowHint)
        self.setFixedSize(824,546);self.setWindowIcon(QIcon(icon()))
        self.setStyleSheet("""QWidget {background:#111420;color:#f4f2fa;font-size:15px}
        QLabel {background:transparent} QPushButton {background:#23283a;border:1px solid #3b4056;border-radius:8px;font-weight:600}
        QPushButton:hover {background:#36394f;border-color:#83859a}
        QPushButton#go {color:#271628;background:#ffadcf;border:none;font-size:16px}
        QPushButton#go:hover {background:#ffcee3}
        QPushButton#link {background:transparent;color:#8ce8d9;border:none;text-align:left}
        QPushButton#link:hover {color:white}
        QLineEdit {background:#1b2031;border:1px solid #3b425a;border-radius:8px;padding:0 13px;color:#fcfaff}
        QLineEdit:focus {border-color:#ffadcf}
        QCheckBox {spacing:9px;color:#bcc1d4;font-size:14px}
        QCheckBox::indicator {width:15px;height:15px;border:1px solid #767e95;border-radius:4px;background:#1b2031}
        QCheckBox::indicator:checked {background:#8ce8d9;border:2px solid #d2fff4;width:13px;height:13px}
        QProgressBar{background:#2b3147;border:none;border-radius:4px} QProgressBar::chunk{background:#8be8d6;border-radius:4px}""")
        def label(t,x,y,w,h,size=15,c='#f6f5ff',bold=400):
            a=QLabel(t,self);a.setGeometry(x,y,w,h);a.setStyleSheet(f'color:{c};font-size:{size}px;font-weight:{bold}');a.setWordWrap(True);return a
        def btn(t,x,y,w,h,fn,name=''):
            b=QPushButton(t,self);b.setGeometry(x,y,w,h);b.setObjectName(name);b.clicked.connect(fn);b.setCursor(Qt.PointingHandCursor);return b
        label('罪 城 声 浪',43,106,155,34,20,'#f6d4e7',600)
        label('HUD   /   V2.0',43,146,190,22,12,'#aaaac4',600)
        self.quit=btn('×',774,12,35,33,self.close)
        self.quit.setStyleSheet('background:#b4101223;border:none;font-size:22px;border-radius:15px')
        self.head=label('',40,208,742,40,23,'#fff8fc',650)
        self.note=label('',41,251,746,32,15,'#b6bdd2')
        self.path=QLineEdit(self);self.path.setGeometry(40,297,603,48)
        self.path.setPlaceholderText(r'例如  D:\GTA6\GTA6lmb')
        self.pick=btn('选择文件夹',654,297,130,48,self.browse)
        self.exe=btn('直接选择启动器 .exe   ↗',41,353,256,34,self.file,'link')
        self.game=btn('选择游戏本体 .exe   ↗',310,353,249,34,self.game_file,'link')
        self.tip=label('',41,391,742,49,14,'#aab1c9')
        self.option=QCheckBox('恢复安装前的字幕版本',self);self.option.setGeometry(40,474,527,44)
        self.next=btn('检查安装位置   →',589,470,195,49,self.advance,'go')
        self.prev=btn('←   返回',41,471,105,46,self.start)
        self.bar=QProgressBar(self);self.bar.setGeometry(42,332,739,9);self.bar.setRange(0,0);self.bar.hide()
        self.detail=label('',41,249,740,120,15,'#c6ccdf')
        self.job=Job(self);self.job.result.connect(self.finish)
        self.path.returnPressed.connect(self.advance)
        self.start()
        for p in [Path(sys.argv[1]) if len(sys.argv)>1 else Path.cwd(),Path(r'D:\GTA6\GTA6lmb')]:
            if (p/'bin/game_scarlett_master.exe').is_file() or (p/'game_scarlett_master.exe').is_file():
                self.path.setText(str(p));break
    def paintEvent(self,e):
        p=QPainter(self);art(p);p.fillRect(40,447,744,1,QColor('#292f42'));p.end()
    def mousePressEvent(self,e):
        if e.position().y()<188:self.windowHandle().startSystemMove()
    def closeEvent(self,e):
        if self.job.isRunning():e.ignore()
    def choose_game(self,paths,nearby):
        items=[str(d) for d in paths]
        title='在相邻位置发现游戏，请确认版本' if nearby else '选择要安装的游戏版本'
        value,ok=QInputDialog.getItem(self,'ViceWave',title,items,0,False)
        if ok and value:
            self.path.setText(value)
            return Path(value)
    def game_file(self):
        x=QFileDialog.getOpenFileName(self,'选择游戏本体',self.path.text(),'游戏本体 ('+GAME+')')[0]
        if x:self.path.setText(str(Path(x).parent))
    def file(self):
        x=QFileDialog.getOpenFileName(self,'选平时启动游戏的程序','','启动器 (*.exe)')[0]
        if x:self.path.setText(str(Path(x).parent))
    def browse(self):
        x=QFileDialog.getExistingDirectory(self,'选启动器所在文件夹',self.path.text())
        if x:self.path.setText(x)
    def start(self):
        self.option.setGeometry(40,474,527,44);self.state=0;self.next.setText('检查安装位置   →');self.next.show()
        for w in (self.path,self.note,self.pick,self.exe,self.game,self.option):w.show()
        self.option.setChecked(False);self.option.setText('恢复安装前的字幕版本（仅回退时勾选）')
        self.prev.hide();self.detail.hide()
        self.head.setText('选择启动器或游戏本体')
        self.note.setText('先退出游戏和启动器。选择程序或文件夹，安装器会自动查找游戏，无需 bin 文件夹。')
        self.tip.setText('启动器与游戏分开存放？点击「选择游戏本体」，找到 game_scarlett_master.exe。')
    def advance(self):
        if self.state==3:self.close();return
        j=self.job
        if self.state==0:
            try:
                j.d=resolve(self.path.text(),self.choose_game)
                for x in ['plugins','plugins/locales','profiles']:core.safe(j.d/x)
                j.old=core.previous(j.d);j.back=self.option.isChecked()
                if j.back and (j.old!='ViceWave' or not (j.d/'plugins/ViceWave/installed-681.txt').is_file()):raise ValueError('未找到本安装器安装的版本。正常安装请取消下方勾选。')
                j.changes,txt=([],'将还原本次安装前的字幕状态，保留共享的 VISE。') if j.back else core.identify(j.d)
            except Exception as e:self.tip.setText(str(e));return
            self.head.setText('确认恢复' if j.back else '确认安装位置与组件')
            for w in (self.note,self.path,self.exe,self.game,self.pick,self.option):w.hide()
            self.detail.setText(str(j.d)+'\n\n'+txt);self.detail.show()
            self.prev.show();self.state=1
            if j.changes:
                self.option.setGeometry(41,365,741,31);self.option.setText('同时安装或更新 VISE 0.7.1（推荐）');self.option.setChecked(True);self.option.show()
            self.tip.setText('当前字幕文件将保存在备份目录。' if j.back else '适用游戏 1.0.2.1。升级会备份原版并保留布局和快捷键。')
            self.next.setText('确认恢复' if j.back else '开始安装   →')
        elif self.state==1:
            if j.changes and not self.option.isChecked():
                if not (j.d/'vise_core.dll').exists() and not core.ask('没有 VISE，字幕无法显示。仍然只安装字幕吗？'):return
                j.changes=[]
            self.state=2
            for w in (self.prev,self.next,self.option,self.detail,self.quit):w.hide()
            self.head.setText('正在恢复字幕' if j.back else '正在安装 ViceWave')
            self.tip.setText('请稍候，完成之前不要启动游戏。');self.bar.show();j.start()
    def finish(self,ok,text):
        self.state=3;self.bar.hide();self.next.show();self.quit.show();self.detail.show();self.next.setText('完成' if ok else '关闭')
        self.head.setText(('恢复完成' if self.job.back else '安装完成') if ok else '未能完成操作')
        self.detail.setText('备份位置\n'+text if ok else text)
        self.tip.setText(('已保留 VISE。' if self.job.back else ('通过原启动器进入游戏。默认 F1 打开设置，F2 查看键位提示。' if (self.job.d/'vise_core.dll').exists() else '请先安装可用的 VISE，才能加载字幕。')) if ok else '请检查文件占用和写入权限。日志位于 %LOCALAPPDATA%\\ViceWave-Setup.log')
if __name__=='__main__':
    app=QApplication(['ViceWave']);app.setStyle('Fusion')
    font=QFont('Microsoft YaHei UI' if os.name=='nt' else 'Noto Sans CJK SC');app.setFont(font)
    w=Window();w.show()
    if os.name!='nt':
        w.path.setText(r'D:\GTA6\GTA6lmb');app.processEvents()
        icon().save('ViceWave.ico')
        w.grab().save('/tmp/ui681.png')
    else:sys.exit(app.exec())

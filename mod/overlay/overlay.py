# SPDX-License-Identifier: GPL-3.0-only
"""Companion for ViceWave. Receives display data only, never captures input."""
import os, sys, struct, ctypes as C, time, traceback
from pathlib import Path
BASE = Path(__file__).resolve().parent
LOG = Path(os.environ.get("LOCALAPPDATA",str(BASE))) / "ViceWave.log"
def log(line):
    try:
        with LOG.open("a", encoding="utf8") as out:
            out.write(time.strftime("%Y-%m-%d %H:%M:%S ") + str(line)+"\n")
    except OSError:
        pass

def samples(ms):
    i=min(ms//3600,2)
    zh,en=[("各单位注意，目标正向海岸方向移动。","All units, subject moving toward the coast."),
           ("正在沿海岸搜索，请地面单位检查码头。","Searching the coast. Check the pier."),
           ("重新目视目标，路障已设置。","Visual regained. Roadblock in place.")][i]
    t=i*3.6
    dep=[dict(unit="空中单位",stage="on_scene" if i else "en_route",label="空中单位已到场" if i else "空中单位在途", updatedAt=3.6 if i else 0)]
    if i:
        dep.append(dict(unit="路障",stage="on_scene" if i==2 else "requested", label="路障已设置" if i==2 else "路障待部署",updatedAt=t))
    status=dict(location=dict(place="大桥" if i==2 else "码头",updatedAt=t),deployments=dep)
    if i!=2: status["search"]=dict(state="active",updatedAt=t)
    if i: status["visual"]=dict(state="regained" if i==2 else "lost",updatedAt=t)
    return dict(status=status,caption=dict(visible=True,provisional=False,stableText=zh,text=zh,
                sourceText=en,speakerRole="air_dispatch" if i==1 else "dispatcher",audioId=str(i+1),updatedAt=t) if ms<10600 else None)

def load_music(path):
    result={}
    try:
        for row in path.read_text(encoding="utf-8-sig",errors="replace").splitlines():
            try:
                key,title,artist=row.split("\t",2)
                result[int(key,16)]=(title,artist)
            except ValueError:continue
    except OSError:log("music.vsmd unavailable")
    return result

class Police:
    def __init__(self):
        self.status={}
        self.entries={}
        self.parts={}
        self.last=-100
    def ingest(self,raw,now,uid):
        for row in raw.splitlines():
            fields=row.split("|")
            if len(fields)<2:continue
            k=fields[0]
            v=fields[2] if len(fields)>2 else fields[1]
            if not v:continue
            fact=dict(updatedAt=now)
            s=self.status
            state={"目视追捕":"visual","重新目视":"regained","失去目视":"lost","接到报案":"reported","疑似发现":"suspected"}.get(v)
            if k in ("V","W") and state:s["visual"]=dict(fact,state=state)
            elif k=="S":
                state={"搜寻中":"active","已下达搜索指令":"ordered","已请求搜索":"ordered","已下达撤回指令":"standdown"}.get(v)
                if state:s["search"]=dict(fact,state=state)
            elif k=="L":s["location"]=dict(fact,place=v)
            elif k=="T":s["threat"]=dict(fact,label=v,certainty=fields[3] if len(fields)>3 else "")
            elif k=="M":s["mobility"]=dict(fact,description=v)
            elif k in ("A","C"):
                self.parts[k]=v
                s["appearance"]=dict(fact,description=" · ".join(dict.fromkeys(self.parts.values())))
            elif k=="K":s["tracker"]=dict(fact,label=v,active="丢失" not in v)
            elif k=="X":s["suspects"]=dict(fact,label=v,state="split" if "分散" in v else "multiple" if "多" in v else "identified" if "确认" in v else "")
            elif k=="E":s["majorEvent"]=dict(fact,label=v)
            elif k=="D":
                unit=next((u for u in ("空中单位","特警","战术单位","国安局","军方","坦克","路障","警犬","水上单位","海岸警卫队") if u in v),None)
                if not unit:continue
                stage=next((t for a,t in (("已到场","on_scene"),("在途","incoming"),("部署中","deploying"),("已撤离","withdrawn"),("撤离中","leaving"),("返航中","leaving"),("不可用","unavailable"),("等待","pending")) if a in v),"reported")
                s["deployments"]=[d for d in s.get("deployments",[]) if d["unit"]!=unit and now-d["updatedAt"]<25]+[dict(fact,unit=unit,label=v,stage=stage,assetId=uid)]
    def read(self,data,now):
        x,y,size,lang,opacity,on=struct.unpack_from("<6I",data,24836)
        if not on:self.__init__();return {}
        if now-self.last>31:self.__init__()
        self.last=now
        calls=[]
        keep={}
        for i in range(3):
            start=24860+4432*i
            ident,kind,role=struct.unpack_from("<QII",data,start)
            if not ident:continue
            uid=str(ident)
            at=self.entries.get(uid,now)
            keep[uid]=at
            def get(off,n=2048):
                return data[start+16+off:start+16+off+n].split(b'\0',1)[0].decode("utf8","replace")
            zh,en=get(0),get(2048)
            if uid not in self.entries:self.ingest(get(4096,320),now,uid)
            text=(en or zh) if lang==2 else (zh or en)
            who={1:"dispatcher",2:"officer",3:"air_dispatch",4:"military"}.get(role,{2:"dispatcher",3:"air_dispatch",1:"officer",5:"officer"}.get(kind,""))
            if text:calls.append(dict(audioId=uid,identity=uid,updatedAt=at,speakerRole=who,visible=True,
                provisional=False,stableText=text,text=text,sourceText=en if lang==0 and en!=text else ""))
        self.entries=keep
        rx,ry=struct.unpack_from("<II",data,38156)
        return dict(rx=rx,ry=ry,voiceSize=struct.unpack_from("<I",data,38168)[0],status=self.status.copy(),captions=calls,x=x,y=y,size=size,opacity=opacity,live=True)

def unpack_scene(data,v,music):
    x=struct.unpack_from("<34I",data,8292)
    def channel(row):
        return dict(x=row[0],y=row[1],size=row[2],opacity=row[4],color="#%06x"%row[5])
    def line(offset,lang):
        zh,en=(data[j:j+2048].split(b'\0',1)[0].decode("utf8","replace") for j in (offset,offset+2048))
        return dict(main=(en or zh) if lang==2 else (zh or en),
                    second=en if lang==0 and zh and en!=zh else "")
    d=channel((v[10],v[11],v[12],v[13],v[15],v[14]))
    english=v[13]==2
    for i,name in enumerate(("first","other")):
        if not v[17+i]:continue
        cap=line(84+4096*i,v[13])
        npc=x[i]==0
        def letter(n):return chr(n) if 65<=n<=90 else ""
        suffix=letter(v[19+i]) or ("B" if i else "A")
        if letter(x[2+i]):suffix+="/"+letter(x[2+i])
        role=("NPC " if npc else "Officer ") if english else ("路人" if npc else "警员")
        cap.update(prefix=role+suffix+(": " if english else "："),tint="#F38DBD" if npc else "#8FB8FF")
        d[name]=cap
    if x[29]:
        b=channel(x[5:11])
        cap=line(8428,x[8])
        cap["prefix"]=(("Podcast: " if x[4] else "Radio: ") if x[8]==2 else ("播客：" if x[4] else "电台："))
        cap["tint"]="#F38DBD"
        b["line"]=cap
        d["cast"]=b
    if x[31]:
        s=channel(x[11:17])
        title,artist=next((music[k] for k in x[17:26] if k and k in music),("Radio",""))
        if x[33]==2:title,artist="Midnight Drive","Vice City Radio"
        rows=[line(8428+4096*i,x[14]) if x[29+i] else dict(main="",second="") for i in (1,2,3)]
        idx,start,end,pos,nxt,addr=struct.unpack_from("<6I",data,24812)
        cues=[]
        for offset,row in enumerate(rows,-1):
            if not row["main"]:continue
            cues.append(dict(index=idx+offset,original=row["second"] or row["main"],translation=row["main"],
                startSeconds=(start if offset==0 else nxt if offset>0 else 0)/1000,
                endSeconds=(end if offset==0 else start if offset<0 else nxt)/1000))
        s.update(mode=2 if x[14]==0 else 0,music=dict(title=title or "Radio",artist=artist,
            currentIndex=idx,positionSeconds=pos/1000,cues=cues,audioId=f"{x[17]}:{addr}"))
        d["song"]=s
    return d

def main():
    from ctypes import wintypes as W
    from PySide6.QtCore import Qt,QTimer,QUrl,qInstallMessageHandler,QObject as CQObject
    from PySide6.QtGui import QGuiApplication,QColor,QSurfaceFormat
    from PySide6.QtQuick import QQuickView
    if sys.argv[1:]==["--check"]:
        app=QGuiApplication(["ViceWave"])
        view=QQuickView()
        view.setSource(QUrl.fromLocalFile(str(BASE/"Overlay.qml")))
        item=view.rootObject()
        if not item: raise RuntimeError(str(view.errors()))
        view.resize(1920,1080)
        item.setProperty("clock",4.5)
        item.setProperty("policeData",samples(4500))
        item.setProperty("route",3)
        app.processEvents()
        if not item.findChild(CQObject,"policeOverlay"):
            raise RuntimeError("Police QML not instantiated")
        sys.path.append(str(BASE))
        from detect import Detector
        if sys.platform=="win32":Detector()
        item.setProperty("dialogue",dict(first=dict(main="测试",second="Test",prefix="路人A：",tint="#F38DBD"),x=50,y=89,size=27,opacity=100,color="#ffffff"))
        item.setProperty("obstacle",[0,.8,1,.2])
        item.setProperty("route",1)
        app.processEvents()
        item.setProperty("dialogue",dict(x=50,y=89,size=27,opacity=100,color="#ffffff",
            song=dict(x=87,y=49,size=27,mode=2,opacity=100,music=dict(audioId="test",currentIndex=1,
                title="Test",artist="Preview",positionSeconds=0,cues=[dict(index=1,startSeconds=0,
                endSeconds=3,translation="测试",original="Test")]))))
        for _ in range(4):app.processEvents()
        lyric=item.findChild(CQObject,"radioLyricsOverlay")
        if not lyric or lyric.property("currentCueIndex")!=1:raise RuntimeError("Lyrics QML unavailable")
        item.setProperty("route",2)
        app.processEvents()
        if not item.findChild(CQObject,"layoutPanel") or not item.findChild(CQObject,"keyGuide") or not item.findChild(CQObject,"startupHint"):
            raise RuntimeError("HUD guide unavailable")
        log("self-test passed")
        return
    name,pid=sys.argv[1],int(sys.argv[2])
    kernel=C.WinDLL("kernel32",use_last_error=True)
    user=C.WinDLL("user32",use_last_error=True)
    def api(dll,n,r,*args):
        f=getattr(dll,n); f.restype=r; f.argtypes=args; return f
    H=C.c_void_p; D=W.DWORD; B=W.BOOL; I=C.c_int
    parent=api(kernel,"OpenProcess",H,D,B,D)(0x100000,False,pid)
    mapping=api(kernel,"OpenFileMappingW",H,D,B,W.LPCWSTR)(6,False,name)
    if not parent or not mapping: raise C.WinError(C.get_last_error())
    base=api(kernel,"MapViewOfFile",H,H,D,D,D,C.c_size_t)(mapping,6,0,0,38272)
    if not base: raise C.WinError(C.get_last_error())
    fields=(C.c_uint32*21).from_address(base)
    wait=api(kernel,"WaitForSingleObject",D,H,D)
    ticks=api(kernel,"GetTickCount",D)
    foreground=api(user,"GetForegroundWindow",H)
    owner=api(user,"GetWindowThreadProcessId",D,H,C.POINTER(D))
    client=api(user,"GetClientRect",B,H,C.POINTER(W.RECT))
    origin=api(user,"ClientToScreen",B,H,C.POINTER(W.POINT))
    iconic=api(user,"IsIconic",B,H)
    move=api(user,"SetWindowPos",B,H,H,I,I,I,I,D)
    if hasattr(user,"SetProcessDpiAwarenessContext"):
        api(user,"SetProcessDpiAwarenessContext",B,H)(-4)
    qInstallMessageHandler(lambda typ,ctx,msg: log(msg))
    app=QGuiApplication(["ViceWave"])
    app.setQuitOnLastWindowClosed(False)
    fmt=QSurfaceFormat();fmt.setAlphaBufferSize(8)
    view=QQuickView()
    app.setApplicationName("ViceWave")
    app.setApplicationDisplayName("ViceWave · 罪城声浪")
    view.setTitle("ViceWave · 罪城声浪")
    view.setFormat(fmt)
    view.setFlags(Qt.Tool|Qt.FramelessWindowHint|Qt.WindowStaysOnTopHint|Qt.WindowTransparentForInput|Qt.WindowDoesNotAcceptFocus|Qt.NoDropShadowWindowHint)
    view.setColor(QColor("transparent"))
    view.setResizeMode(QQuickView.SizeRootObjectToView)
    view.setSource(QUrl.fromLocalFile(str(BASE/"Overlay.qml")))
    root=view.rootObject()
    if not root: raise RuntimeError(str(view.errors()))
    hwnd=int(view.winId())
    frames=0
    def rendered():
        nonlocal frames
        frames+=1
    view.frameSwapped.connect(rendered,Qt.QueuedConnection)
    sys.path.append(str(BASE))
    from detect import Detector
    music=load_music(BASE.parent/"music.vsmd")
    detector=Detector() if (BASE/"AutoDetect.on").is_file() else None
    police=Police()
    police_key=None
    previous_box=None
    epoch=time.monotonic()
    rect=None; key=None; route=0; ready=0; last_ms=0
    def clear():
        nonlocal route,rect,key
        fields[3]=0
        if route or view.isVisible():
            root.setProperty("route",0)
            root.setProperty("hint",False)
            view.hide()
        route=0; rect=None; key=None
    last_bind=None
    def update():
        nonlocal last_bind
        nonlocal route,rect,key,ready,last_ms,police_key,previous_box
        if fields[1] or wait(parent,0)!=258:
            clear();app.quit();return
        seq=fields[0]
        if seq&1: return
        data=C.string_at(base,38272)
        if seq!=fields[0]:return
        v=struct.unpack_from("<21I",data)
        target=v[5]+(v[6]<<32)
        nxt=v[8];ms=v[9]
        opid=D();r=W.RECT();pt=W.POINT()
        if not nxt:fields[2]=ticks()
        if (v[4]!=pid or not nxt or not target or foreground()!=target or iconic(target)
            or not owner(target,C.byref(opid)) or opid.value!=pid or ((ticks()-v[7])&0xffffffff)>450
            or not client(target,C.byref(r)) or not origin(target,C.byref(pt)) or min(r.right,r.bottom)<32):
            clear();return
        if route!=nxt or (nxt==3 and last_ms>ms):
            root.setProperty("route",0)
            police_key=None;previous_box=None
            root.setProperty("policeData",{})
            key=None;route=nxt; ready=frames+1;fields[3]=0
        bg,ink,voice=struct.unpack_from("<3I",data,38260)
        if root.property("voiceInk")!=voice:root.setProperty("voiceInk",voice)
        if root.property("cardInk")!=ink:root.setProperty("cardInk",ink)
        if root.property("cardBg")!=bg:root.setProperty("cardBg",bg)
        bind=struct.unpack_from("<4I",data,38244)
        if bind!=last_bind:
            root.setProperty("shortcuts",list(bind))
            last_bind=bind
        if bool(root.property("hint"))!=bool(data[38164]):
            root.setProperty("hint",bool(data[38164]))
        last_ms=ms
        if nxt==2:
            k=(ms,data[38172:])
            if key!=k:
                root.setProperty("guideState",ms)
                root.setProperty("panelData",list(struct.unpack_from("<12I6f",data,38172)))
        elif nxt==3:
            k=(ms//3600,ms>=10600)
            root.setProperty("clock",ms/1000)
            if key!=k:
                x,y,size,lang,opacity,_=struct.unpack_from("<6I",data,24836)
                rx,ry=struct.unpack_from("<II",data,38156)
                root.setProperty("policeData",dict(samples(ms),voiceSize=struct.unpack_from("<I",data,38168)[0],x=x,y=y,size=size,rx=rx,ry=ry))
        else:
            box=struct.unpack_from("<4f",data,8276)
            if detector and not ms and (v[17] or v[18]) and not box[2]:
                box=detector.poll(target,r.right,r.bottom)
            if box!=previous_box:
                root.setProperty("obstacle",list(box))
                previous_box=box
            pk=data[24836:38172]
            now=time.monotonic()-epoch
            if data[24856]:root.setProperty("clock",now)
            if pk!=police_key:
                root.setProperty("policeData",police.read(data,now))
                police_key=pk
            k=(data[40:68],bool(v[17]),bool(v[18]),data[76:8276],data[8292:8404],data[8408:24824],data[24828:24836])
            if key!=k:
                root.setProperty("dialogue",unpack_scene(data,v,music))
                root.setProperty("test",bool(data[8424]))
        key=k
        if root.property("route")!=nxt:root.setProperty("route",nxt)
        pos=(pt.x,pt.y,r.right,r.bottom)
        if pos!=rect:
            if not move(hwnd,-1,*pos,0x0010|0x0200):clear();return
            if not view.isVisible():view.show()
            if not move(hwnd,-1,*pos,0x0010|0x0200):clear();return
            rect=pos; log("client=%s DPR=%.2f"%(pos,view.devicePixelRatio()))
        if view.isExposed() and frames>=ready and fields[8]==route:
            fields[2]=ticks();fields[3]=route
    def tick():
        try:update()
        except Exception:
            log(traceback.format_exc());clear();app.quit()
    timer=QTimer();timer.setTimerType(Qt.PreciseTimer);timer.timeout.connect(tick);timer.start(12)
    log("ready")
    app.exec()
    fields[3]=0
    api(kernel,"UnmapViewOfFile",B,H)(base)
    for handle in (mapping,parent):api(kernel,"CloseHandle",B,H)(handle)

if __name__=="__main__":
    try:main()
    except Exception:
        log(traceback.format_exc())
        sys.exit(1)

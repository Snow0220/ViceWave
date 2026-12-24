"""Optional local sampling of the game client only. Pixels are never logged."""
import ctypes as C
import time
EMPTY=(0,0,0,0)

# Each byte contributes one bit, so shifts by eight move exactly one pixel.
_LIGHT=bytes(int(n>180) for n in range(256))
_DARK=bytes(int(n<90) for n in range(256))

def classify(px,w,h):
    # Same blue-channel thresholds and three neighbours on each side as before.
    # Operate per row: never let a neighbour cross the client image boundary.
    if w<12 or h<5:return False
    valid=((1<<((w-6)*8))-1)<<24
    first=-1
    count=0
    for y in range(h):
        row=px[y*w*4:(y+1)*w*4:4]
        light=int.from_bytes(row.translate(_LIGHT),'little') & valid
        if not light:continue
        dark=int.from_bytes(row.translate(_DARK),'little')
        if not dark:continue
        near=dark | (dark<<8) | (dark<<16)
        hits=light & (near<<8) & (near>>24)
        if hits.bit_count()>=6:
            if first<0:first=y
            if y-first>=h*.9:return False
            count+=1
    return count>=5

class Detector:
    def __init__(self):
        self.last=0
        self.active=False
        self.count=0
        self.target=None
        self.user=C.WinDLL("user32")
        self.g=C.WinDLL("gdi32")
        H,I,D=C.c_void_p,C.c_int,C.c_uint32
        for lib,name,res,args in [
            (self.user,"GetDC",H,[H]),(self.user,"ReleaseDC",I,[H,H]),
            (self.g,"CreateCompatibleDC",H,[H]),(self.g,"CreateDIBSection",H,[H,H,D,H,H,D]),
            (self.g,"SelectObject",H,[H,H]),(self.g,"DeleteObject",I,[H]),
            (self.g,"DeleteDC",I,[H]),(self.g,"StretchBlt",I,[H,I,I,I,I,H,I,I,I,I,D])]:
            fn=getattr(lib,name);fn.restype=res;fn.argtypes=args
    def poll(self,target,width,height):
        now=time.monotonic()
        if self.target!=target or now-self.last>.5:
            self.active=False;self.count=0;self.target=target
        if now-self.last>=.095:
            self.last=now
            hit=self.sample(target,width,height)
            self.count=min(2,self.count+1) if hit else 0
            self.active=self.count>=2
        return (.24,.82,.52,.17) if self.active else EMPTY
    def sample(self,target,width,height):
        g=self.g
        src=self.user.GetDC(target)
        if not src:return False
        dc=bmp=old=None
        try:
            dc=g.CreateCompatibleDC(src)
            if not dc:return False
            w,h=640,96
            info=(C.c_int32*11)(40,w,-h,32*65536+1)
            bits=C.c_void_p()
            bmp=g.CreateDIBSection(src,info,0,C.byref(bits),None,0)
            if not bmp or not bits.value:return False
            old=g.SelectObject(dc,bmp)
            if not old or not g.StretchBlt(dc,0,0,w,h,src,int(width*.24),int(height*.82),
                                         int(width*.52),int(height*.17),0x00CC0020):return False
            g.GdiFlush()
            return classify(C.string_at(bits,w*h*4),w,h)
        finally:
            if old:g.SelectObject(dc,old)
            if bmp:g.DeleteObject(bmp)
            if dc:g.DeleteDC(dc)
            self.user.ReleaseDC(target,src)

class BackgroundDetector:
    """One outstanding sample. The GUI never waits for a desktop readback."""
    def __init__(self, detector):
        import threading
        self.detector=detector
        self.request=threading.Event()
        self.busy=False
        self.last=0
        self.current=None
        self.result=None
        self.seq=0
        self.next_poll=0
        self.task=None
        threading.Thread(target=self._run,daemon=True,name='ViceWave obstacle').start()

    def _run(self):
        while True:
            self.request.wait()
            self.request.clear()
            seq,args=self.task
            try:
                if getattr(self,'previous',None)!=seq:
                    self.detector.target=None
                    self.previous=seq
                box=self.detector.poll(*args)
                self.result=(seq,time.monotonic(),box)
            except Exception:
                self.result=None
            finally:
                self.busy=False

    def poll(self,target,width,height):
        now=time.monotonic()
        args=(target,width,height)
        if self.current!=args or now-self.last>.5:
            self.seq+=1
            self.current=args
            self.next_poll=now+.16
        self.last=now
        if not self.busy and now>=self.next_poll:
            self.next_poll=now+.15
            self.busy=True
            self.task=(self.seq,args)
            self.request.set()
        result=self.result
        if result and result[0]==self.seq and now-result[1]<.5:
            return result[2]
        return EMPTY

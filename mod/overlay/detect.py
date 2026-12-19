"""Optional local sampling of the game client only. Pixels are never logged."""
import ctypes as C
import time
EMPTY=(0,0,0,0)

def classify(px,w,h):
    # Count light strokes bounded by dark pixels across rows of subtitle text.
    rows=[]
    for y in range(h):
        hits=0
        row=px[y*w*4:(y+1)*w*4:4]
        for x in range(3,w-3):
            if row[x]>180 and min(row[x-3:x])<90 and min(row[x+1:x+4])<90:
                hits+=1
        if hits>=6: rows.append(y)
    return len(rows)>=5 and rows[-1]-rows[0]<h*.9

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

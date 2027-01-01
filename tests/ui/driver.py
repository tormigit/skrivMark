"""Drives the real app through window messages, with its own temporary settings folder."""
import ctypes as C, ctypes.wintypes as W, os, subprocess, sys, tempfile, time, shutil, struct
u=C.WinDLL('user32',use_last_error=True); g=C.WinDLL('gdi32'); k=C.WinDLL('kernel32')
u.SetProcessDpiAwarenessContext(C.c_void_p(-4))
LR=C.c_ssize_t
u.SendMessageW.restype=LR; u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t]
u.SendMessageTimeoutW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t,W.UINT,W.UINT,C.POINTER(C.c_size_t)]
u.PostMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t]
CB=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
ROOT=os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE=os.environ.get('APP_EXE',os.path.join(ROOT,'build','skrivmark.exe'))
def cls(h):
    b=C.create_unicode_buffer(200); u.GetClassNameW(h,b,200); return b.value
def title(h):
    b=C.create_unicode_buffer(500); u.GetWindowTextW(h,b,500); return b.value
def tops(pid=None,klass=None):
    r=[]
    def f(h,_):
        p=W.DWORD(); u.GetWindowThreadProcessId(h,C.byref(p))
        if (pid is None or p.value==pid) and (klass is None or cls(h)==klass): r.append(h)
        return True
    u.EnumWindows(CB(f),0); return r
def kids(h,klass=None):
    r=[]
    def f(c,_):
        if klass is None or cls(c)==klass: r.append(c)
        return True
    u.EnumChildWindows(h,CB(f),0); return r
class App:
    def __init__(s,*args,home=None,wait=True,env={}):
        s.home=home or tempfile.mkdtemp(prefix='sm ui æ ')
        e=dict(os.environ,APPDATA=s.home,LOCALAPPDATA=s.home,**env)
        s.t0=time.perf_counter()
        s.p=subprocess.Popen([EXE,*args],env=e)
        s.w=None
        if wait:
            while time.perf_counter()-s.t0<10:
                t=[h for h in tops(s.p.pid,'skrivMark.Window') if u.IsWindowVisible(h)]
                if t:
                    s.w=t[0]; s.e=kids(s.w,'Scintilla')[0]
                    u.SendMessageW(s.e,2006,0,0)   # round trip: the message loop answers
                    s.ready=time.perf_counter()-s.t0; break
                time.sleep(0.001)
            assert s.w,'no window'
    def sci(s,m,w=0,l=0): return u.SendMessageW(s.e,m,w,l)
    def text(s):
        n=s.sci(14)+1; b=C.create_unicode_buffer(n*2+10)
        u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_void_p]
        u.SendMessageW(s.e,13,n+5,C.cast(b,C.c_void_p))
        u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t]
        return b.value
    def point(s,pos): return s.sci(2164,0,pos),s.sci(2165,0,pos)
    def click(s,pos,dx=4):
        x,y=s.point(pos); l=((y+6)<<16)|((x+dx)&0xffff)
        u.PostMessageW(s.e,0x201,1,l); u.PostMessageW(s.e,0x202,0,l); s.sync()
    def bar(s,x,y=20,to=None):   # a click in the header, at 100% scaling; x<0 counts from the right
        d=u.GetDpiForWindow(s.w)/96; r=W.RECT(); u.GetClientRect(s.w,C.byref(r)); u.UpdateWindow(s.w)
        at=lambda q:(int(y*d)<<16)|int(q*d if q>=0 else r.right+q*d)
        u.PostMessageW(s.w,0x201,1,at(x)); u.PostMessageW(s.w,0x202,0,at(x if to is None else to)); s.sync()
    def double(s,pos,dx=4):
        x,y=s.point(pos); l=((y+6)<<16)|((x+dx)&0xffff)
        for m in (0x201,0x202,0x203,0x202): u.PostMessageW(s.e,m,m!=0x202,l)
        s.sync()
    def cmd(s,i,sync=True):
        u.PostMessageW(s.w,0x111,i,0)
        if sync: s.sync()
    def sync(s,t=0.08): time.sleep(t); u.SendMessageW(s.w,0,0,0)
    def key(s,vk,*mods,to=None):
        me=k.GetCurrentThreadId(); th=u.GetWindowThreadProcessId(s.w,None)
        u.AttachThreadInput(me,th,True)
        old=(C.c_ubyte*256)(); u.GetKeyboardState(old)
        st=(C.c_ubyte*256)()
        for m in mods: st[m]=0x80
        u.SetKeyboardState(st)
        h=to or s.e
        u.PostMessageW(h,0x100,vk,1); s.sync(); u.PostMessageW(h,0x101,vk,0xC0000001); s.sync(0.02)
        u.SetKeyboardState((C.c_ubyte*256)()); u.AttachThreadInput(me,th,False)
    def type(s,t):
        for c in t: u.PostMessageW(s.e,0x102,ord(c),1)
        s.sync()
    def shot(s,name,h=None):
        from PIL import Image
        h=h or s.w
        r=W.RECT(); u.GetWindowRect(h,C.byref(r)); w,hh=r.right-r.left,r.bottom-r.top
        dc=u.GetDC(0); m=g.CreateCompatibleDC(dc); b=g.CreateCompatibleBitmap(dc,w,hh); g.SelectObject(m,b)
        u.PrintWindow(h,m,2)
        bi=struct.pack('IiiHHIIiiII',40,w,-hh,1,32,0,0,0,0,0,0); buf=C.create_string_buffer(w*hh*4)
        g.GetDIBits(m,b,0,hh,buf,bi,0)
        Image.frombuffer('RGB',(w,hh),buf,'raw','BGRX',0,1).save(name)
        g.DeleteObject(b); g.DeleteDC(m); u.ReleaseDC(0,dc)
    def dialog(s): 
        d=[h for h in tops(s.p.pid,'#32770') if u.IsWindowVisible(h)]; return d[0] if d else None
    def answer(s,i):   # TDM_CLICK_BUTTON
        for _ in range(50):
            d=s.dialog()
            if d: break
            time.sleep(.05)
        assert d,'no dialog'; time.sleep(.3)
        u.PostMessageW(d,0x400+102,i,0); time.sleep(.4)
    def close(s,ans=None):
        u.PostMessageW(s.w,0x10,0,0)
        if ans is not None: s.answer(ans)
        try: s.p.wait(5)
        except Exception: s.p.kill(); raise
        return s.p.returncode
for f in 'GetDC CreateCompatibleDC CreateCompatibleBitmap SelectObject'.split():
    fn=getattr(g if f!='GetDC' else u,f); fn.restype=C.c_void_p
g.CreateCompatibleDC.argtypes=[C.c_void_p]; g.CreateCompatibleBitmap.argtypes=[C.c_void_p,C.c_int,C.c_int]; g.SelectObject.argtypes=[C.c_void_p]*2
g.DeleteObject.argtypes=g.DeleteDC.argtypes=[C.c_void_p]; g.GetDIBits.argtypes=[C.c_void_p,C.c_void_p,W.UINT,W.UINT,C.c_void_p,C.c_void_p,W.UINT]
u.PrintWindow.argtypes=[W.HWND,C.c_void_p,W.UINT]; u.ReleaseDC.argtypes=[W.HWND,C.c_void_p]

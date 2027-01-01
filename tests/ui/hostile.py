"""Tries to break the real app: planted DLLs, forged messages, locked files, hostile Markdown, a full disk.
Usage: python tests/ui/hostile.py [group ...]   (default: all, in parallel)
APP_EXE is the program to test and PLANT the DLL made from tests/plant.cpp (skipped without it).
Only made-up files and own settings folders are used.
"""
from driver import *
import html.parser, http.server, json, asyncio, itertools, threading, traceback
HERE=os.path.dirname(os.path.abspath(__file__)); D=tempfile.mkdtemp(prefix='sm fiendtlig æ '); bad=0; apps=[]
PLANT=os.environ.get('PLANT'); CLOSE,OPEN,SAVE,TAB,NEXT,PREVIEW,FIND=0x10,101,102,119,120,106,105
for f,a in (('OpenProcess',[W.DWORD,W.BOOL,W.DWORD]),('CreateFileW',[W.LPCWSTR,W.DWORD,W.DWORD,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]),('CloseHandle',[C.c_void_p]),('GetModuleHandleW',[W.LPCWSTR]),('GetProcAddress',[C.c_void_p,C.c_char_p]),
            ('VirtualProtectEx',[C.c_void_p,C.c_void_p,C.c_size_t,W.DWORD,C.c_void_p]),('WriteProcessMemory',[C.c_void_p,C.c_void_p,C.c_char_p,C.c_size_t,C.c_void_p])):
    fn=getattr(k,f); fn.argtypes=a; fn.restype=C.c_void_p if f in('OpenProcess','CreateFileW','GetModuleHandleW','GetProcAddress') else W.BOOL
u.SendMessageTimeoutW.restype=LR
def ok(c,n):
    global bad
    bad+=not c; print(('ok   ' if c else 'FAIL ')+n,flush=True); return c
def wr(n,b):
    p=os.path.join(D,n); os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(b); return p
def rd(p): return open(p,'rb').read()
def start(*x,**y): a=App(*x,**y); apps.append(a); a.sync(.4); return a
def until(f,s=8):
    end=time.time()+s
    while time.time()<end:
        r=f()
        if r: return r
        time.sleep(.05)
def alive(a): return a.p.poll() is None
def ping(a,ms=5000):  # False when the window does not answer in time
    r=C.c_size_t(); return bool(u.SendMessageTimeoutW(a.w,0,0,0,2,ms,C.byref(r)))
def hold(p,access,share): return k.CreateFileW(p,access,share,None,3,0x02000000,None)
def dialogs(a): return [h for h in tops(a.p.pid,'#32770') if u.IsWindowVisible(h)]
def home(settings=None):
    h=tempfile.mkdtemp(prefix='hjem ',dir=D); f=os.path.join(h,'skrivMark','settings.json'); os.mkdir(os.path.dirname(f))
    if settings is not None: open(f,'wb').write(settings if isinstance(settings,bytes) else json.dumps(settings).encode())
    return h,f
def end(a,*answers):  # closes, and answers the questions that come
    u.PostMessageW(a.w,CLOSE,0,0)
    for x in answers: a.answer(x)
    try: return a.p.wait(8)
    except subprocess.TimeoutExpired: a.p.kill(); return 'did not close'
def patch(a,name,code):  # replaces a Windows function in the tested process only
    at=k.GetProcAddress(k.GetModuleHandleW('kernelbase.dll'),name); old=W.DWORD(); h=int(a.p._handle)
    assert k.VirtualProtectEx(h,at,len(code),0x40,C.byref(old)) and k.WriteProcessMemory(h,at,code,len(code),None)

def planted():
    if not PLANT: return print('skipped planted DLLs (PLANT is not set)')
    names='dwmapi uxtheme bcrypt version cryptbase msimg32 propsys profapi wldp textshaping textinputframework coremessaging windowscodecs dwrite d2d1 d3d11 dxgi dcomp userenv winmm iphlpapi edputil windows.storage twinapi.appcore linkinfo ntshrui cscapi mswsock'.split()
    for where in ('program','document'):
        place=os.path.join(D,'nedlastet '+where); os.mkdir(place); exe=EXE
        if where=='program': exe=shutil.copy(EXE,place)
        for n in names: shutil.copy(PLANT,os.path.join(place,n+'.dll'))
        doc=wr(f'nedlastet {where}\\les.md',b'# Hei\n\n- [ ] a\n'); log=os.path.join(D,where+'.log'); h,_=home({'preview':True})
        p=subprocess.Popen([exe,doc],env=dict(os.environ,APPDATA=h,LOCALAPPDATA=h,PLANT_LOG=log),cwd=place)
        w=until(lambda:[x for x in tops(p.pid,'skrivMark.Window') if u.IsWindowVisible(x)],5); web=w and until(lambda:kids(w[0],'Chrome_WidgetWin_0') or kids(w[0],'Chrome_WidgetWin_1'),15)
        time.sleep(1)
        if w: u.PostMessageW(w[0],0x111,OPEN,0); time.sleep(2)   # the file dialog loads many more
        used=sorted({os.path.basename(x).lower() for x in open(log,encoding='utf-16-le').read().split('\n') if x}) if os.path.exists(log) else []
        ok(not used and bool(w),f'no DLL next to the {where} is loaded {used or ("" if w else "(did not start)")}'); ok(bool(web),'  and the preview works'); p.kill()

def forged():
    src=wr('meldinger.md',b'- [ ] a\n\ntekst\n'); skip={2,CLOSE,0x12,0x82,0x111,0x112,0x0B,0x0A}; crashed=[]
    def one(a,h,m,w,l):
        r=C.c_size_t(); u.PostMessageW(h,m,w,l)
        try: u.SendMessageTimeoutW(h,m,w,l,2,300,C.byref(r))
        except OSError: pass   # Windows read the bad pointer in this process and sent nothing
        u.SendMessageTimeoutW(a.w,0,0,0,2,1500,C.byref(r))
        for d in dialogs(a): u.PostMessageW(d,CLOSE,0,0)
    def fresh(): a=start(src); a.cmd(FIND); return a,{'window':a.w,'pane':kids(a.w,'skrivMark.Pane')[0],'edit':kids(a.w,'Edit')[0]}
    a,at=fresh()
    for which in ('window','pane','edit'):
        for m in itertools.chain(range(0x400),range(0x8000,0x8010)):
            if m in skip or (which!='window' and m>=0x400): continue
            for w,l in ((0x1234,0x12345678),(0,0),(C.c_size_t(-8).value,-8)):
                one(a,at[which],m,w,l)
                if not alive(a) or not u.IsWindow(a.w): crashed.append(f'{which} {m:#x} ({w&0xffff:#x}, exit {a.p.wait(5)&0xffffffff:#x})'); a,at=fresh(); break
    ok(not crashed,f'forged messages do not crash the app {crashed}')
    k32=C.WinDLL('kernel32')
    class Copy(C.Structure): _fields_=[('d',C.c_size_t),('n',W.DWORD),('p',C.c_void_p)]
    u.SendMessageTimeoutW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_void_p,W.UINT,W.UINT,C.POINTER(C.c_size_t)]
    for data in (b'',b'x',b'\0'*3,b'A\0'*5000,os.urandom(4001),('\0'.join('\\\\.\\pipe\\x|CON|NUL|C:\\|::|a*b?|\\\\?\\|'.split('|'))+'\0').encode('utf-16-le'),'\0'.encode('utf-16-le')*500):
        b=C.create_string_buffer(data,max(1,len(data))); c=Copy(0x736d3031,len(data),C.cast(b,C.c_void_p) if data else None); r=C.c_size_t()
        u.SendMessageTimeoutW(a.w,0x4A,0,C.cast(C.byref(c),C.c_void_p),2,3000,C.byref(r)); time.sleep(.3)
        for _ in range(8):
            for d in dialogs(a): u.PostMessageW(d,CLOSE,0,0)
            time.sleep(.1)
    u.SendMessageTimeoutW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t,W.UINT,W.UINT,C.POINTER(C.c_size_t)]
    ok(alive(a) and ping(a),'odd data in WM_COPYDATA'); a.p.kill()
    a=start(src); real=wr('sluppet æ 🏔.md',b'sluppet'); data=struct.pack('IiiII',20,0,0,0,1)+(real+'\0\0').encode('utf-16-le'); k.GlobalAlloc.restype=k.GlobalLock.restype=C.c_void_p; k.GlobalLock.argtypes=k.GlobalUnlock.argtypes=[C.c_void_p]
    h=k.GlobalAlloc(0x42,C.c_size_t(len(data))); C.memmove(k.GlobalLock(h),data,len(data)); k.GlobalUnlock(h); u.PostMessageW(a.e,0x233,h,0); a.sync(.6); ok(a.text()=='sluppet','a real dropped file still opens'); a.p.kill()

def closing():
    a=start(wr('lukk.md',b'x\n')); a.type('Q'); a.cmd(OPEN,False); d=until(a.dialog); time.sleep(.8); u.PostMessageW(a.w,CLOSE,0,0); time.sleep(.8)
    ok(bool(d) and alive(a) and bool(u.IsWindow(a.w)),'a forced close while a file dialog is open is ignored')
    for d in dialogs(a): u.PostMessageW(d,0x111,2,0)
    until(lambda:not a.dialog()); a.sync(.4); ok(alive(a) and a.text()=='Qx\n','  the text is still there')
    u.PostMessageW(a.w,CLOSE,0,0); until(a.dialog); time.sleep(.3); u.PostMessageW(a.w,CLOSE,0,0); a.sync(.5); ok(alive(a) and len(dialogs(a))==1,'a second close while the question is open'); a.answer(2)
    q=wr('to.md',b'y\n'); subprocess.run([EXE,q],env=dict(os.environ,APPDATA=a.home,LOCALAPPDATA=a.home),timeout=8); a.sync(.4); a.type('W')
    a.cmd(NEXT); a.sci(2176); a.cmd(NEXT); u.PostMessageW(a.w,0x111,TAB,0); u.PostMessageW(a.w,0x111,TAB,0); time.sleep(1)   # the first file is saved again, only the second has changes
    a.answer(101); time.sleep(.5); extra=a.dialog() is not None
    if extra: a.answer(101)
    time.sleep(.3); ok(not extra and alive(a) and a.text()=='x\n','closing a tab again while its question is open closes only that tab'); a.p.kill()
    a=start(wr('lukk.md',b'x\n')); a.cmd(114,False); time.sleep(.5); u.PostMessageW(a.w,CLOSE,0,0)
    try: r=a.p.wait(6)
    except subprocess.TimeoutExpired: r='still open'
    ok(r==0,f'a forced close while the menu is open ({r})')
    h,f=home({'theme':'light'}); a=start(home=h); a.cmd(111); r=u.SendMessageW(a.w,0x11,0,0); u.SendMessageW(a.w,0x16,1,0); saved=json.loads(rd(f))
    ok(r==1 and saved['theme']=='dark','settings are saved when Windows shuts down'); end(a)

def settings():
    good={'theme':'dark','wrap':False,'lineNumbers':True,'zoom':3,'lastFolder':'C:\\','width':700,'height':500,'maximized':False,'preview':False}
    for name,share,during in (('exclusively at start',0,False),('exclusively all the time',0,True),('for reading all the time, but not against replacing',4,True),('by an editor',7,True)):
        h,f=home(good); x=hold(f,0xC0000000,share); a=start(home=h)
        if not during: k.CloseHandle(x)
        a.cmd(108); end(a)
        if during: k.CloseHandle(x)
        s=json.loads(rd(f)); ok(s['theme']=='dark' and s['zoom']==3 and s['width']==700,f'settings locked {name} are not replaced by defaults {({k:v for k,v in s.items() if k in good and good[k]!=v})}')
    for name,data in (('random bytes',os.urandom(200000)),('cut off',json.dumps(good).encode()[:60]),('nested','{"theme":'.encode()*50000),('zeros',bytes(300000)),
                      ('huge numbers',b'{"theme":"dark","zoom":99999999999999999999,"width":-2147483648,"height":1e999}'),('60 MB',b'{'+b','.join(b'"k%d":"vvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvvv"'%i for i in range(1100000))+b',"theme":"dark"}')):
        h,f=home(data); t=time.time(); a=start(home=h); t=time.time()-t-.4; ok(a.w is not None and alive(a) and t<1.5,f'damaged settings: {name} ({t:.1f} s)'); a.cmd(108); ok(end(a)==0,'  closes')

def layout():
    for n in (1,6):
        a=start(*[wr(f'smal {n}{i} med et langt navn.md',b'- [ ] a\n') for i in range(n)],home=home({'preview':True,'lineNumbers':True,'width':320,'height':200})[0]); a.cmd(FIND); a.sync(.5)
        u.SetWindowPos(a.w,0,0,0,10,10,0x16); a.sync(.3); c=W.RECT(); u.GetClientRect(a.w,C.byref(c)); o=W.POINT(0,0); u.ClientToScreen(a.w,C.byref(o)); boxes=[]
        for h in kids(a.w):
            if u.GetParent(h)==a.w and u.IsWindowVisible(h): r=W.RECT(); u.GetWindowRect(h,C.byref(r)); boxes.append((cls(h),r.left-o.x,r.top-o.y,r.right-o.x,r.bottom-o.y))
        hit=[(p,q) for p,q in itertools.combinations(boxes,2) if p[1]<q[3] and q[1]<p[3] and p[2]<q[4] and q[2]<p[4]]; out=[b for b in boxes if b[1]<0 or b[3]>c.right or b[4]>c.bottom or b[3]-b[1]<20 or b[4]-b[2]<10]
        ok(len(boxes)==8 and not hit and not out,f'smallest window ({c.right}x{c.bottom}), {n} file(s): nothing overlaps or is cut off {hit+out}'); a.shot(os.path.join(tempfile.gettempdir(),f'skrivmark-small-{n}.png')); end(a)

def saving():
    env=lambda a:dict(os.environ,APPDATA=a.home,LOCALAPPDATA=a.home)
    p=os.path.join(D,'ny.md'); a=start(p); a.type('mitt'); wr('ny.md',b'deres'); a.sync(.7)
    if a.dialog(): a.answer(2)
    a.cmd(SAVE,False); time.sleep(.6); ok(rd(p)==b'deres' and a.dialog() is not None,'a new file that somebody else has made is not overwritten without a question')
    if a.dialog(): a.answer(2)
    end(a,101) if '●' in title(a.w) else end(a)
    for name,share in (('locked by another program',0),('open without permission to replace it',3)):
        p=wr('laast.md',b'original'); a=start(p); a.type('A'); x=hold(p,0x80000000,share); a.cmd(SAVE,False); d=until(a.dialog,4); ok(d is not None and rd_shared(p,x)==b'original' and '●' in title(a.w),f'{name}: message, still unsaved'); a.answer(1); k.CloseHandle(x)
        a.cmd(SAVE); a.sync(.3); ok(rd(p)==b'Aoriginal','  saves when it is free'); end(a); ok(not left(D),'  no temporary file left')
    full=bytes.fromhex('b970000000'+'48b8')+C.c_uint64(k.GetProcAddress(k.GetModuleHandleW('ntdll.dll'),b'RtlSetLastWin32Error')).value.to_bytes(8,'little')+bytes.fromhex('4883ec28ffd04883c42831c0c3')
    p=wr('full.md',b'original'); a=start(p); a.type('B'); patch(a,b'WriteFile',full); a.cmd(SAVE,False); d=until(a.dialog,4); ok(d is not None and rd(p)==b'original' and '●' in title(a.w) and not left(D),'a full disk: message, original intact, still unsaved'); a.p.kill()
    def dialog_save(a,cmd,name):  # types a name in the real dialog and presses Save
        a.cmd(cmd,False); d=until(a.dialog); time.sleep(1); e=[h for h in kids(d,'Edit') if u.IsWindowVisible(h)][0]; b=C.create_unicode_buffer(name); u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_void_p]; u.SendMessageW(e,0xC,0,C.cast(b,C.c_void_p)); u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t]; u.PostMessageW(d,0x111,1,0); time.sleep(1.2)
    long='å'*200+' 🏔'; a=start(wr('kilde.md',b'kilde')); a.type('S'); dialog_save(a,103,D+'\\'+long+'.md'); ok(rd(D+'\\'+long+'.md')==b'Skilde' and title(a.w).startswith('å') and rd(D+'\\kilde.md')==b'kilde','Save as through the dialog'); dialog_save(a,104,D+'\\'+long+'.html'); ok(b'Skilde' in rd(D+'\\'+long+'.html') and alive(a),'  and Export'); end(a)
    p=wr('avbrutt.md',b'original'*1000); a=start(p); a.type('C'); patch(a,b'FlushFileBuffers',b'\xeb\xfe'); a.cmd(SAVE,False); time.sleep(1); ok(rd(p)==b'original'*1000,'a crash while saving leaves the original'); a.p.kill(); a.p.wait(); [os.remove(x) for x in left(D)]
    p=wr('skrivebeskyttet.md',b'x'); a=start(p); a.type('D'); os.chmod(p,0o444); a.cmd(SAVE,False); ok(until(a.dialog,4) is not None and rd(p)==b'x','a read-only file: message'); a.p.kill(); os.chmod(p,0o666)
    os.mkdir(D+'\\mappe'); p=wr('mappe\\f.md',b'x'); a=start(p); a.type('E'); a.sync(.3); moved=True
    try: shutil.rmtree(D+'\\mappe')
    except OSError: moved=False
    a.sync(.6); a.cmd(SAVE,False); d=until(a.dialog,3); ok(d is not None and '●' in title(a.w) if not os.path.exists(p) else True,f'the folder disappears: message, still unsaved (removed: {moved})'); a.p.kill()
    p=wr('en.md',b'en\n'); q=wr('to.md',b'to\n'); a=start(p,q); a.type('F'); a.cmd(NEXT); wr('to.md',b'annet\n'); a.sync(.5); a.cmd(SAVE); a.cmd(NEXT); a.sync(.5)
    if a.dialog(): a.answer(2)
    ok(a.text()=='Fto\n','a hidden tab keeps its unsaved text when the file changes'); a.cmd(SAVE,False); time.sleep(.5); ok(rd(q)==b'annet\n' and a.dialog() is not None,'  and saving asks'); a.p.kill()
    os.mkdir(D+'\\ekte'); subprocess.run(['cmd','/c','mklink','/J',D+'\\lenke',D+'\\ekte'],capture_output=True); a=start(D+'\\lenke\\n.md'); a.type('G'); a.cmd(SAVE); a.sync(.3); subprocess.run([EXE,D+'\\ekte\\n.md'],env=env(a),timeout=8); a.sync(.4)
    a.cmd(NEXT); a.type('H'); n=a.text(); a.cmd(NEXT); ok(a.text()==n,'one file reached by two paths is one tab'); a.p.kill()
def rd_shared(p,x):
    k.ReadFile.argtypes=[C.c_void_p,C.c_void_p,W.DWORD,C.c_void_p,C.c_void_p]; k.SetFilePointer.argtypes=[C.c_void_p,C.c_long,C.c_void_p,W.DWORD]
    b=C.create_string_buffer(1000); n=W.DWORD(); k.SetFilePointer(x,0,None,0); k.ReadFile(x,b,1000,C.byref(n),None); return b.raw[:n.value]
def left(d): return [os.path.join(d,x) for x in os.listdir(d) if x.endswith('.tmp')]

def hangs():  # one long row of the same sign, and one image repeated many times
    a=start()
    def one(t,n):
        p=wr(f'rekke {ord(t[0])} {len(t)}.md',(t*(n//len(t))).encode()); t0=time.time(); b=App(p,wait=False); apps.append(b); b.w=until(lambda:[h for h in tops(b.p.pid,'skrivMark.Window') if u.IsWindowVisible(h)],8); b.w=b.w and b.w[0]
        good=bool(b.w) and ping(b,4000); s=time.time()-t0
        if good: u.PostMessageW(kids(b.w,'Scintilla')[0],0x102,97,1); time.sleep(.8); good=ping(b,1500)
        ok(good,f'a line of 1 MB of {t!r} ({s:.1f} s)'); b.p.kill()
    for t in ('`','*','_','~','-','#','[','![','<','> ',' `',' **','|'): one(t,1000000)
    a.p.kill(); wr('stor.bmp',b'BM'+bytes(10_000_000)); p=wr('gjenta.md',b'![](stor.bmp)\n\n'*60); o=D+'\\gjenta.html'; r=subprocess.run([EXE,'--export-html',p,o],timeout=60).returncode; n=os.path.getsize(o); ok(r==0 and n<400_000_000,f'a small file with one image 60 times exports to {n//1000000} MB')

def names():
    for name in ('kort 🏔.md','n'*240+'.md','🏔'*120+'.md','æ'*251+'.md'):
        p=wr(name,b'- [ ] a\n'); a=start(p); a.click(2); a.cmd(SAVE,False); time.sleep(.6); d=a.dialog(); ok(d is None and rd(p)==b'- [x] a\n',f'saves a file with a name of {len(name.encode("utf-16-le"))//2} characters'); a.p.kill()
    deep=D
    for _ in range(6): deep=os.path.join(deep,'lang mappe æøå 🏔 '+'x'*40)
    p='\\\\?\\'+deep; os.makedirs(p); open(p+'\\f.md','wb').write(b'- [ ] a\n![b](b.png)\n'); from PIL import Image; Image.new('RGB',(9,9)).save(p+'\\b.png')
    for path in (deep+'\\f.md',p+'\\f.md'):
        open(p+'\\f.md','wb').write(b'- [ ] a\n![b](b.png)\n'); a=start(path); a.click(2); a.cmd(SAVE,False); time.sleep(.6); ok(a.dialog() is None and rd(p+'\\f.md').startswith(b'- [x]'),f'saves in a path of {len(path)} characters'); a.p.kill()
        o=D+'\\lang.html'; r=subprocess.run([EXE,'--export-html',path,o],timeout=10).returncode; ok(r==0 and 'data:image/png' in open(o,encoding='utf-8').read(),'  and exports with its image')
    n=240-len(D)-1; near=os.path.join(D,'k'*n); os.mkdir(near); name='bilde '+'b'*30+'.png'; Image.new('RGB',(9,9)).save('\\\\?\\'+os.path.join(near,name)); m=os.path.join(near,'f.md'); open(m,'wb').write(f'![b](<{name}>)'.encode())
    r=subprocess.run([EXE,'--export-html',m,o],timeout=10).returncode; ok(r==0 and 'data:image/png' in open(o,encoding='utf-8').read(),'an image just past 260 characters is shown')

HITS=[]
class Listener(http.server.BaseHTTPRequestHandler):  # stands in for the attacker's server
    def do_GET(s): HITS.append(s.path); s.send_response(200); s.end_headers()
    do_POST=do_HEAD=do_OPTIONS=do_CONNECT=do_GET
    def log_message(s,*x): pass
def nasty(port):
    H=f'http://127.0.0.1:{port}'; secret=wr('hemmelig.png',png('blue')); wr('dok\\inne.png',png('red')); wr('dok\\farlig.svg',f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="30" height="30" onload="fetch(\'{H}/svgjs\')"><script>fetch("{H}/svgscript")</script><image href="{H}/svgimg" width="9" height="9"/><style>@import url({H}/svgcss)</style><rect width="30" height="30" fill="red"/></svg>'.encode())
    subprocess.run(['cmd','/c','mklink','/J',D+'\\dok\\ut',D],capture_output=True)
    images=[f'{H}/img',f'//127.0.0.1:{port}/img2','../hemmelig.png','..\\hemmelig.png','%2e%2e/hemmelig.png','..%5chemmelig.png','%252e%252e/hemmelig.png','.. /hemmelig.png','.../hemmelig.png','ut/hemmelig.png','file:///'+secret.replace('\\','/'),secret.replace('\\','/'),'\\\\127.0.0.1\\c$\\x.png','%5C%5C127.0.0.1%5Cc$%5Cx.png','\\\\?\\'+secret,'inne.png:strøm.png','data:image/svg+xml,<svg onload=1>','CON.png','x"onerror="document.title=1.png']
    links=['javascript:document.title=1','JaVaScRiPt&#58;document.title=1','java&#x0a;script:document.title=1','&#1;javascript:document.title=1','data:text/html,<script>document.title=1</script>','file:///C:/Windows/win.ini','vbscript:x','ms-settings:','search-ms:query=x','http://x"onmouseover="document.title=1','https://preview.invalid/page/x']
    raw=['<script>document.title=1</script>','<img src=x onerror="document.title=1">',f'<iframe src="{H}/frame"></iframe>',f'<link rel=stylesheet href="{H}/css">',f'<meta http-equiv=refresh content="0;url={H}/meta">','<svg onload="document.title=1">',f'<style>*{{background:url({H}/style)}}</style>',f'<form action="{H}/form"><input name=a autofocus onfocus="document.title=1">','</main></form><script>document.title=1</script>','<!--><script>document.title=1</script>-->','<!-- a --><script>document.title=1</script>','<br onclick=1>','<br/onload=1>','`<script>1</script>`']
    md='---\ntitle: "</pre><script>document.title=1</script>"\n---\n\n![ok](inne.png)\n\n![svg](farlig.svg)\n\n'+''.join(f'![b{i}](<{x}>)\n\n' if '<' not in x else f'![b{i}]({x})\n\n' for i,x in enumerate(images))+''.join(f'[l{i}](<{x}>)\n\n' if '<' not in x else f'[l{i}]({x})\n\n' for i,x in enumerate(links))+''.join(f'{x}\n\ntekst {x} tekst\n\n| a |\n|---|\n| {x} |\n\n' for x in raw)+f'[ok]({H}/klikk)\n\n```"><script>document.title=1</script>\nx\n```\n\n![<script>document.title=1</script>](x "\\"><script>1</script>")\n'
    return wr('dok\\fiendtlig "><.md'.replace('"','').replace('>','').replace('<',''),md.encode())
def png(c):
    from PIL import Image; import io; b=io.BytesIO(); Image.new('RGB',(40,20),c).save(b,'PNG'); return b.getvalue()
ALLOWED={'html':{'lang'},'head':set(),'meta':{'charset','http-equiv','content','name'},'title':set(),'style':set(),'body':set(),'form':{'method'},'main':{'id'},'blockquote':set(),'ul':set(),'ol':{'start'},'li':{'class'},'hr':set(),'pre':{'class'},'code':set(),'div':{'class'},'p':set(),'table':set(),'thead':set(),'tbody':set(),'tr':set(),'th':{'class'},'td':{'class'},'em':set(),'strong':set(),'del':set(),'a':{'rel','href'},'span':{'class','role','aria-disabled','aria-checked','title'},'img':{'alt','src'},'br':set(),**{f'h{i}':set() for i in range(1,7)}}
class Check(html.parser.HTMLParser):
    def __init__(s): super().__init__(); s.wrong=[]; s.images=[]
    def handle_starttag(s,t,at):
        at=dict(at)
        if t not in ALLOWED or set(at)-ALLOWED[t]: s.wrong.append((t,at))
        if t=='a' and not at['href'].lower().startswith(('http://','https://','mailto:')): s.wrong.append((t,at))
        if t=='img': s.images.append(at['src'][:22]);
        if t=='img' and not at['src'].startswith('data:image/'): s.wrong.append((t,at))
def content():
    from ui_tests import cdp
    srv=http.server.ThreadingHTTPServer(('127.0.0.1',0),Listener); port=srv.server_port; threading.Thread(target=srv.serve_forever,daemon=True).start(); p=nasty(port); o=D+'\\ut.html'
    r=subprocess.run([EXE,'--export-html',p,o],timeout=20).returncode; c=Check(); text=open(o,encoding='utf-8').read(); c.feed(text); ok(r==0 and not c.wrong,f'exported HTML has only harmless tags and links {c.wrong[:3]}'); ok(len(c.images)==2,f'  and only the two images in the folder {c.images}')
    edge=next(x for x in (os.path.expandvars(y+'\\Microsoft\\Edge\\Application\\msedge.exe') for y in ('%ProgramFiles(x86)%','%ProgramFiles%')) if os.path.exists(x))
    dom=subprocess.run([edge,'--headless','--disable-gpu','--no-first-run','--user-data-dir='+D+'\\edge','--virtual-time-budget=3000','--dump-dom','file:///'+o.replace('\\','/')],capture_output=True,timeout=40).stdout.decode('utf-8','replace'); ok('id="doc"' in dom and '<title>fiendtlig' in dom and not HITS,f'  a browser shows it without scripts or requests {HITS}')
    a=start(p,home=home({'preview':True})[0],env=dict(WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS='--remote-debugging-port=9377')); time.sleep(3.5)
    async def go(call,js,click,ev):
        tags=await js("[...document.querySelectorAll('*')].map(e=>e.tagName.toLowerCase()+' '+[...e.attributes].map(a=>a.name).join())"); extra={'button':{'class','role','aria-label','aria-checked','formaction'}}
        wrong={t for t in tags if t.split(' ')[0] not in {**ALLOWED,**extra} or {x for x in t.split(' ')[1].split(',') if x}-{**ALLOWED,**extra}[t.split(' ')[0]]}; ok(len(tags)>100 and not wrong,f'preview has only harmless tags {wrong}')
        im=await js("[...document.images].map(i=>[i.alt,i.naturalWidth])"); ok(im==[['ok',40],['svg',30]],f'  and only the two images in the folder {im}')
        ok(await js('document.title')=='' and await js('scrollX')==0,'  no script ran')
        for i in range(await js("document.querySelectorAll('a').length")):
            h=await js(f"document.querySelectorAll('a')[{i}].href"); ok(h.startswith(('http://127.0.0.1','http://x','https://preview.invalid')),'  link '+h[:50])
        await js(f"document.body.append(Object.assign(new Image,{{src:'http://127.0.0.1:{port}/js'}}))")
        for e in (f"fetch('http://127.0.0.1:{port}/fetch')",):
            r=await call('Runtime.evaluate',expression=e+".then(()=>'open',()=>'blocked')",awaitPromise=True,returnByValue=True); ok(r['result'].get('value')=='blocked','  the page cannot reach the network')
        await js("document.querySelectorAll('a').forEach(a=>a.dispatchEvent(new MouseEvent('mouseover',{bubbles:true})))"); r=await js("(()=>{const b=[...document.querySelectorAll('a')].pop();b.scrollIntoView();const r=b.getBoundingClientRect();return [r.x+4,r.y+4]})()"); await call('Input.dispatchMouseEvent',type='mouseMoved',x=r[0],y=r[1]); await asyncio.sleep(1)
        ok(not HITS,f'nothing reached the listening server {HITS}')
    asyncio.run(cdp(9377,go))
    web=[int(x) for x in subprocess.run(['powershell','-NoProfile','-c',f"(Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe' AND ParentProcessId={a.p.pid}\").ProcessId"],capture_output=True,text=True).stdout.split()]
    for x in web: subprocess.run(['taskkill','/F','/PID',str(x)],capture_output=True)   # children of the tested app
    time.sleep(1.5); a.type('Hei'); ok(alive(a) and a.text().startswith('Hei'),'the preview process dies: the editor goes on'); a.cmd(PREVIEW); a.cmd(PREVIEW)
    ok(bool(until(lambda:kids(a.w,'Chrome_WidgetWin_0') or kids(a.w,'Chrome_WidgetWin_1'),8)),'  and the preview starts again when it is turned off and on'); a.p.kill(); srv.shutdown()

def leaks():
    a=start(wr('lekk.md',b'- [ ] a\n'*300)); h=int(a.p._handle); n=W.DWORD(); mem=(C.c_size_t*10)(); ps=C.WinDLL('psapi'); ps.GetProcessMemoryInfo.argtypes=[C.c_void_p,C.c_void_p,W.DWORD]
    def now(): a.sync(.3); mem[0]=80; ps.GetProcessMemoryInfo(h,C.byref(mem),80); k.GetProcessHandleCount(C.c_void_p(h),C.byref(n)); return u.GetGuiResources(C.c_void_p(h),0),u.GetGuiResources(C.c_void_p(h),1),n.value,mem[9]//1024 if mem[9] else mem[7]//1024
    u.GetGuiResources.argtypes=[C.c_void_p,W.DWORD]
    def round_(times):
        for i in range(times):
            a.cmd(100,False); a.cmd(110+i%2,False); a.cmd(FIND,False); a.cmd(117,False); a.cmd(108,False); u.PostMessageW(a.w,0x111,TAB,0); u.SendMessageW(a.w,0,0,0); u.UpdateWindow(a.w); u.SetWindowPos(a.w,0,0,0,700+i%7*20,500,0x16)
    round_(30); b=now(); round_(300); c=now(); ok(c[0]-b[0]<8 and c[1]-b[1]<8 and c[2]-b[2]<20 and c[3]-b[3]<6000,f'no leak in 300 tabs, themes and searches (GDI, windows, handles, KB: {b} to {c})')
    for i in range(150): a.cmd(100,False)
    u.SendMessageW(a.w,0,0,0); a.type('x'); t=time.time(); a.sync(0); a.cmd(NEXT); ok(alive(a) and time.time()-t<1,f'150 tabs ({time.time()-t:.2f} s)'); a.shot(os.path.join(tempfile.gettempdir(),'skrivmark-many.png')); ok(end(a,101)==0,'  closes')

if __name__=='__main__':
    parts=sys.argv[1:] or ['planted','forged','closing','settings','layout','saving','names','hangs','content','leaks']
    if len(parts)>1:
        runs=[subprocess.Popen([sys.executable,__file__,p],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env=dict(os.environ,PYTHONIOENCODING='utf-8')) for p in parts]
        for r in runs: print(r.communicate()[0].decode())
        sys.exit(any(r.returncode for r in runs))
    try: globals()[parts[0]]()
    except Exception: traceback.print_exc(); bad+=1
    finally:
        for a in apps:
            if alive(a): a.p.kill()
    time.sleep(.5); [shutil.rmtree(a.home,ignore_errors=True) for a in apps]; subprocess.run(['cmd','/c','rmdir',D+'\\dok\\ut'],capture_output=True); subprocess.run(['cmd','/c','rmdir',D+'\\lenke'],capture_output=True)   # links first, so that nothing behind them is deleted
    print(parts[0],'failures',bad); shutil.rmtree('\\\\?\\'+D,ignore_errors=True); sys.exit(bad>0)

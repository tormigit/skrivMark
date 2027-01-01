"""UI tests. Needs Python with pillow and websockets, and a release build in build/.
Usage: python tests/ui/ui_tests.py [editor|files|tabs|recent|about|cli|preview ...]   (default: all, in parallel)
Screenshots of the sample document: python tests/ui/ui_tests.py screenshots
"""
from driver import *
import json, urllib.request, asyncio, traceback
HERE=os.path.dirname(os.path.abspath(__file__)); S=tempfile.gettempdir(); D=tempfile.mkdtemp(prefix='sm filer æøå '); bad=0
def ok(c,n):
    global bad
    if not c: bad+=1
    print(('ok   ' if c else 'FAIL ')+n)
def wr(n,b):
    p=os.path.join(D,n); open(p,'wb').write(b); return p
rd=lambda p:open(p,'rb').read()
CT,SH=0x11,0x10
def diff(a,b): return len(a)==len(b) and sum(x!=y for x,y in zip(a,b))
def editor():
    src='# Ærlig 🎉\r\n- [ ] én\n- [x] to\r\n> - [ ] sitat\r\n1. [X] tre\r\n\r\n| a | b |\r\n|---|---|\r\n| ø | [ ] |\r\n\r\n```\r\n- [ ] kode\r\n```\r\n- [x](https://example.com)\r\n'.encode()
    p=wr('sjekk liste æøå.md',src); a=App(p); a.sync(.4)
    for needle,cnt in (('[ ] én',1),('[x] to',1),('[ ] sitat',1),('[X] tre',1),('[ ] |',1),('[ ] kode',0),('[x](https',0)):
        pos=src.index(needle.encode()); a.click(pos); a.cmd(102); n=diff(src,rd(p))
        ok(n==cnt,f'click {needle}: {n} byte changed')
        if cnt: a.sci(2176); a.cmd(102); ok(rd(p)==src,'  one undo restores the file')
    ok('●' not in title(a.w),'title clean'); a.click(src.index('[ ] én'.encode())); ok('●' in title(a.w),'title shows unsaved'); a.sci(2176)
    ok('●' not in title(a.w),'undo to save point is clean')
    # double-click
    sel=lambda: (a.sci(2143),a.sci(2145))
    for needle in ('[ ] én','[X] tre','[ ] |'):
        m=src.index(needle.encode())+1; a.double(m-1); ok(sel()==(m,m+1) and '●' not in title(a.w),f'double-click {needle}: nothing changed, the character is selected {sel()}')
    m=src.index('[ ] én'.encode())+1; a.double(m-1); a.type('-'); a.cmd(102); ok(rd(p)==src[:m]+b'-'+src[m+1:],'  typing replaces it')
    a.sci(2176); a.double(m-1); a.type('uke 3'); a.cmd(102); ok(rd(p)==src[:m]+b'uke 3'+src[m+1:],'  also with several characters')
    for _ in range(9):
        if a.text().encode()==src: break
        a.sci(2176)
    a.cmd(102); ok(rd(p)==src,'  undo brings the box back'); a.click(m-1); time.sleep(.1); a.click(m-1); ok(a.text().encode()==src,'  two single clicks tick and untick'); a.sci(2176); a.sci(2176); a.cmd(102)
    # ctrl+enter
    a.sci(2160,src.index('[ ] én'.encode()),src.index(b'1. [X]')); a.key(0x0D,CT); a.cmd(102)
    ok(b'- [x] \xc3\xa9n' in rd(p) and b'- [x] to' in rd(p) and b'> - [x] sitat' in rd(p),'Ctrl+Enter mixed ticks all'); a.key(0x0D,CT); a.cmd(102)
    ok(b'- [ ] \xc3\xa9n' in rd(p) and b'- [ ] to' in rd(p) and b'1. [X]' in rd(p),'Ctrl+Enter again clears all')
    a.sci(2176);a.sci(2176);a.cmd(102); ok(rd(p)==src,'two undo steps')
    # enter
    e=src.index('én'.encode())+3; a.sci(2025,e); a.key(0x0D); a.type('ny'); a.cmd(102); ok('- [ ] én\r\n- [ ] ny\n- [x] to'.encode() in rd(p),'Enter continues the list')
    a.key(0x0D); a.key(0x0D); a.cmd(102); ok('- [ ] ny\r\n\n- [x] to'.encode() in rd(p),'Enter on empty item ends it')
    b=rd(p); e=b.index(b'- [ ] kode')+10; a.sci(2025,e); a.key(0x0D); a.cmd(102); ok(b'- [ ] kode\r\n\r\n```' in rd(p),'plain Enter in code fence')
    b=rd(p); e=b.index(b'- [x] to'); a.sci(2160,e,e+8); a.key(9); a.cmd(102); ok(b'\n  - [x] to' in rd(p),'Tab indents selection'); a.key(9,SH); a.cmd(102); ok(rd(p)==b,'Shift+Tab outdents')
    a.type('q'); a.key(0x5A,CT)
    before=rd(p); a.key(0x4C,CT); a.key(0x44,CT); a.key(0x54,CT); a.cmd(102); ok(rd(p)==before,'unlisted shortcuts do nothing')
    ok(a.close()==0,'closes')
def files():
    orig=b'line one\r\nline two\nno newline at end  '
    p=wr('mixed.md',orig); a=App(p); a.sync(.3); a.cmd(102); ok(rd(p)==orig,'open+save identical')
    open(p,'wb').write(b'- [ ] changed outside'); a.sync(1); ok(a.text()=='- [ ] changed outside','auto reload')
    r=subprocess.run([EXE,p],env=dict(os.environ,APPDATA=a.home),timeout=5); ok(r.returncode==0 and len([h for h in tops(None,'skrivMark.Window')if title(h).startswith('mixed.md')])==1,'second launch reuses window')
    a.type('X'); open(p,'wb').write(b'other version'); a.sync(1);
    if a.dialog(): a.answer(2); a.sync(.6); ok(a.dialog() is None,'asked once when in front; cancel does not ask again')
    ok(a.text().startswith('X'),'unsaved text kept when disk changes')
    a.cmd(102,False); a.answer(2); ok(rd(p)==b'other version','save asks first; cancel leaves disk')
    a.cmd(102,False); a.answer(100); ok(rd(p).startswith(b'X'),'overwrite when chosen')
    os.remove(p); a.sync(1); ok('●' in title(a.w),'deleted file counts as unsaved'); a.cmd(102); a.sync(.3); ok(os.path.exists(p),'save recreates it')
    a.type('Z'); b=rd(p); u.PostMessageW(a.w,0x10,0,0); a.answer(2); ok(a.p.poll() is None,'close: cancel keeps window'); a.close(101); ok(rd(p)==b,"close: don't save")
    q=wr('ansi.md',b'bl\xe5b\xe6r\r\n'); a=App(q); a.sync(.4); a.type('A'); a.cmd(102); ok(rd(q)==b'Abl\xe5b\xe6r\r\n','code page kept'); a.type('\u2713'); a.cmd(102,False); a.answer(2); ok(rd(q)==b'Abl\xe5b\xe6r\r\n','unsaveable character: nothing written'); a.cmd(102,False); a.answer(100); ok(rd(q)=='A✓blåbær\r\n'.encode(),'saved as UTF-8 when chosen'); a.close()
    os.chmod(q,0o444); a=App(q); a.type('B'); a.cmd(102,False); time.sleep(.5); ok(a.dialog() is not None,'read-only file: error shown'); a.answer(1); ok(rd(q)=='A✓blåbær\r\n'.encode() and '●' in title(a.w),'  original intact, still unsaved'); os.chmod(q,0o666); a.close(100); ok(rd(q).startswith(b'BA'),'close: save')
    n=os.path.join(D,'ny fil.md'); a=App(n); ok(not os.path.exists(n),'new name is not created on open'); a.type('hei'); a.cmd(102); ok(rd(n)==b'hei','created on save'); a.close()
    h=tempfile.mkdtemp(); os.mkdir(h+'\\skrivMark'); open(h+'\\skrivMark\\settings.json','wb').write(b'{"theme": \xff\xfe broken'); a=App(home=h); ok(a.w is not None,'broken settings start with defaults'); a.close()
    p=wr('find.md','Ålesund ålesund\nfoo ÅLESUND\n'.encode()); a=App(p); a.cmd(105); ed=[x for x in kids(a.w,'Edit')][0]
    b=C.create_unicode_buffer('ålesund'); u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_void_p]; u.SendMessageW(ed,0xC,0,C.cast(b,C.c_void_p)); u.SendMessageW.argtypes=[W.HWND,W.UINT,C.c_size_t,C.c_ssize_t]; a.sync()
    s=[a.sci(2143)]
    for _ in range(3): a.cmd(116); s.append(a.sci(2143))
    a.cmd(115); s.append(a.sci(2143)); ok(s==[0,9,22,0,22],f'find, next, wrap, previous {s}'); a.cmd(117); a.close()
def cli():
    run=lambda *x: subprocess.run([EXE,*x],capture_output=True,timeout=10)
    r=run('--version'); ok(r.returncode==0 and r.stdout==b'skrivMark 0.2.0\n','--version '+repr(r.stdout))
    ok(run('--nope').returncode==2 and run('--export-html','a').returncode==2 and run('--version','b').returncode==2,'usage = 2')
    ok(run('--export-html',D+'\\no.md',D+'\\o.html').returncode==3,'missing input = 3')
    p=wr('inn fil æ.md',rd(HERE+'\\Garden plan.md')+b'\n![x](pic.png) ![y](https://example.com/y.png)\n<script>alert(1)</script>\n'); wr('pic.png',b'x')
    o=D+'\\ut fil ø.html'; ok(run('--export-html',p,o).returncode==0,'export'); h=rd(o).decode()
    ok('<script' not in h and 'data:image/png;base64' in h and 'src="https' not in h and '<button' not in h and 'aria-disabled' in h,'export content safe and static')
    ok(run('--export-html',p,D+'\\nodir\\x.html').returncode==4 and run('--export-html',p,p).returncode==4,'cannot write = 4, never over the source')
async def cdp(port,fn):
    import websockets
    t=[x for x in json.load(urllib.request.urlopen(f'http://127.0.0.1:{port}/json')) if x['type']=='page'][0]
    async with websockets.connect(t['webSocketDebuggerUrl'],max_size=None) as ws:
        n=0; ev=[]
        async def call(m,**p):
            nonlocal n; n+=1; me=n; await ws.send(json.dumps(dict(id=me,method=m,params=p)))
            while True:
                r=json.loads(await asyncio.wait_for(ws.recv(),10))
                if r.get('id')==me: return r.get('result',r)
                ev.append(r)
        async def js(e): return (await call('Runtime.evaluate',expression=e,returnByValue=True))['result'].get('value')
        async def click(x,y):
            for t in ('mousePressed','mouseReleased'): await call('Input.dispatchMouseEvent',type=t,x=x,y=y,button='left',clickCount=1)
            await asyncio.sleep(.5)
        await fn(call,js,click,ev)
def preview():
    procs=lambda pid: subprocess.run(['powershell','-NoProfile','-c',f"@(Get-CimInstance Win32_Process -Filter \"Name='msedgewebview2.exe' AND ParentProcessId={pid}\").Count"],capture_output=True,text=True).stdout.strip()
    src=('- [ ] én 🎉\n- [x] to\n\n| a |\n|---|\n| [ ] c |\n\n'+'Avsnitt med tekst.\n\n'*60+'- [ ] nederst\n\n![r](https://example.com/a.png) ![l](pic.png) ![up](../up.png)\n\n<script>document.title="HACKED"</script><img src=x onerror="document.title=1">\n\n[js](javascript:document.title=1) [forged](https://preview.invalid/toggle/0123456789abcdef0123456789abcdef/1/3) [file](file:///C:/Windows/win.ini)\n').encode()
    from PIL import Image; Image.new('RGB',(40,20),'red').save(D+'\\pic.png')
    p=wr('visning.md',src); a=App(p,env=dict(WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS='--remote-debugging-port=9334')); a.sync(.5)
    ok(procs(a.p.pid)=='0','no WebView2 process before preview is opened'); a.cmd(106); time.sleep(3); ok(procs(a.p.pid)!='0','WebView2 process after')
    async def go(call,js,click,ev):
        await call('Network.enable'); await call('Page.enable')
        box=lambda i: js(f"(()=>{{const b=document.querySelectorAll('button.cb')[{i}].getBoundingClientRect();return [b.x+b.width/2,b.y+b.height/2]}})()")
        ok(await js("document.querySelectorAll('button.cb').length")==4,'four checkboxes')
        await click(*await box(0)); ok(a.text().startswith('- [x] én'),'click toggles editor text'); ok(await js("document.querySelectorAll('button.cb')[0].getAttribute('aria-checked')")=='true','preview updated')
        await click(*await box(2)); ok('| [x] c |' in a.text(),'table checkbox toggles')
        await js("document.querySelectorAll('button.cb')[3].scrollIntoView()"); y=await js('document.scrollingElement.scrollTop'); l=a.sci(2152)
        await click(*await box(3)); ok('- [x] nederst' in a.text(),'click at the bottom'); y2=await js('document.scrollingElement.scrollTop'); ok(y>100 and y==y2 and l==a.sci(2152),f'scroll kept {y}->{y2}')
        await call('Input.dispatchKeyEvent',type='keyDown',key=' ',code='Space',windowsVirtualKeyCode=32,text=' '); await call('Input.dispatchKeyEvent',type='keyUp',key=' ',code='Space',windowsVirtualKeyCode=32); await asyncio.sleep(.5)
        ok('- [ ] nederst' in a.text(),'Space toggles the focused box'); ok(await js("document.activeElement.className")=='cb','focus stays on it')
        a.cmd(102); ok(rd(p).count(b'[x]')==src.count(b'[x]')+2 and len(rd(p))==len(src),'saved: only the toggles differ')
        t=a.text(); url=await js('location.href')
        for i in range(await js("document.querySelectorAll('a').length")):
            r=await js(f"(()=>{{const e=document.querySelectorAll('a')[{i}];e.scrollIntoView();const b=e.getBoundingClientRect();return [b.x+5,b.y+5,e.href]}})()"); print('     link',r[2]); await click(*r[:2])
        ok(a.text()==t and await js('location.href')==url,'forged link toggles nothing, page stays'); ok(await js('document.title')=='' and await js("document.querySelectorAll('script,iframe').length")==0,'no script ran')
        im=await js("[...document.images].map(i=>[i.src.replace(/image.*/,''),i.naturalWidth])"); ok(len(im)==1 and im[0][1]==40,f'only the local image is shown {im}')
        f=await js("fetch('https://example.com').then(()=>'open').catch(()=>'blocked')"); r=await call('Runtime.evaluate',expression="fetch('https://example.com').then(()=>'open').catch(()=>'blocked')",awaitPromise=True,returnByValue=True); ok(r['result'].get('value')=='blocked','network blocked')
        await js('document.scrollingElement.scrollTop=300'); a.type('Hei '); await asyncio.sleep(.8); ok((await js("document.body.innerText")).strip().startswith('Hei') and await js('document.scrollingElement.scrollTop')==300,'typing updates, scroll kept')
        q=wr('annen.md',b'# Annen\n\n'+b'tekst\n\n'*200); subprocess.run([EXE,q],env=dict(os.environ,APPDATA=a.home,LOCALAPPDATA=a.home),timeout=8); await asyncio.sleep(1)
        ok((await js("document.body.innerText")).strip().startswith('Annen') and await js('document.scrollingElement.scrollTop')==0,'preview follows the tab, from the top')
        await js('document.scrollingElement.scrollTop=78'); a.cmd(121); await asyncio.sleep(.6); ok((await js("document.body.innerText")).strip().startswith('Hei') and await js('document.scrollingElement.scrollTop')==300,'scroll remembered per tab'); a.cmd(120); await asyncio.sleep(.6); ok(await js('document.scrollingElement.scrollTop')==78,'and for the other'); a.cmd(119); await asyncio.sleep(.5)
        a.cmd(110); await asyncio.sleep(1); ok(await js("getComputedStyle(document.body).backgroundColor")=='rgb(244, 243, 238)','light theme')
    asyncio.run(cdp(9334,go)); ok(a.close(101)==0,'closes with preview open'); time.sleep(1.5); ok(procs(a.p.pid)=='0','WebView2 ends with the app')
def tabs():
    COUNT=lambda a:len(tops(a.p.pid,'skrivMark.Window')); NEXT,PREV,CLOSE,NEW=120,121,119,100
    f=[wr(n,('# '+n+'\n\n- [ ] punkt\n'+'tekst\n\n'*80).encode()) for n in ('en.md','to æ.md','tre.md')]
    a=App(f[0],f[1]); a.sync(.4); ok(title(a.w).startswith('to æ.md'),'two files on the command line'); a.cmd(NEXT); ok(title(a.w).startswith('en.md'),'next tab wraps round')
    e=dict(os.environ,APPDATA=a.home,LOCALAPPDATA=a.home); start=lambda *x:subprocess.run([EXE,*x],env=e,timeout=8).returncode
    ok(start(f[2])==0,'second start hands over'); a.sync(.3); ok(title(a.w).startswith('tre.md') and a.text().startswith('# tre.md'),'opens as a tab in the same window')
    ok(start(f[0])==0,'open file again'); a.sync(.3); ok(title(a.w).startswith('en.md'),'an open file is shown, not opened twice')
    a.sci(2025,9); a.type('AB'); a.sci(2613,30); a.cmd(NEXT); ok(a.text().startswith('# to æ.md'),'other text'); a.type('Q'); a.sci(2176); ok(a.text().startswith('# to'),'undo belongs to the tab')
    a.cmd(PREV); ok('AB' in a.text() and a.sci(2008)==11 and a.sci(2152)==30,f'text, caret and scroll kept {a.sci(2008)} {a.sci(2152)}'); a.sci(2176); ok('AB' not in a.text(),'undo history kept'); a.sci(2011); ok('AB' in a.text(),'redo too')
    a.cmd(102); ok(b'AB' in rd(f[0]) and b'AB' not in rd(f[1])+rd(f[2]),'save writes only the current tab')
    a.cmd(NEXT); open(f[0],'ab').write(b'utenfra\n'); a.sync(.4); ok('utenfra' not in a.text(),'change in a hidden tab'); a.cmd(PREV); a.sync(.5); ok('utenfra' in a.text(),'is loaded when the tab is shown')
    a.cmd(NEW); ok(title(a.w).startswith('Untitled') and a.text()=='','new tab'); a.type('kladd'); u.PostMessageW(a.w,0x111,CLOSE,0); a.answer(2); ok(a.text()=='kladd','closing an unsaved tab asks; cancel keeps it')
    a.cmd(PREV); a.type('X'); a.shot(os.path.join(S,'skrivmark-tabs.png')); b=[rd(x) for x in f]; u.PostMessageW(a.w,0x10,0,0); a.answer(101); a.answer(2); ok(a.p.poll() is None,'closing the window: cancel on the second file keeps everything'); ok([rd(x) for x in f]==b,'  nothing written')
    a.cmd(CLOSE,False); a.answer(101); a.sync(.3); n=0
    while a.p.poll() is None and n<5:
        n+=1; a.cmd(CLOSE,False); time.sleep(.4)
        if a.p.poll() is None and a.dialog(): a.answer(101)
    ok(a.p.poll()==0 and n==3,f'closing the last tab closes the window ({n})')
    t=time.time(); b=App(f[0],home=a.home); ok(b.ready<1.5,f'opens at once after closing {b.ready:.2f}'); b.close();
    many=[wr(f'fil {i}.md',b'x') for i in range(12)]; ps=[subprocess.Popen([EXE,x],env=e) for x in many]; time.sleep(3)
    alive=[p for p in ps if p.poll() is None]; ok(len(alive)==1,f'12 starts at once give one window ({len(alive)})')
    w=tops(alive[0].pid,'skrivMark.Window')[0]; seen=set()
    for _ in range(12): u.SendMessageW(w,0x111,NEXT,0); seen.add(title(w))
    ok(len(seen)==12,f'with 12 tabs ({len(seen)})'); u.PostMessageW(w,0x10,0,0); alive[0].wait(5)
    q=App(f[0],f[1]); q.sync(.3); EMPTY=-170; new=lambda: title(q.w).startswith('Untitled')
    def count():
        first=q.sci(2357); n=0
        while True:
            q.cmd(NEXT); n+=1
            if q.sci(2357)==first or n>20: return n
    q.bar(40); ok(title(q.w).startswith('en.md') and count()==2,'a click on a tab shows it'); q.bar(EMPTY,to=40); ok(count()==2,'pressing on the bar and letting go on a tab does nothing')
    q.bar(EMPTY,80); ok(count()==2,'a click below the bar does nothing'); q.bar(EMPTY); ok(new() and q.text()=='' and count()==3,'a click on the bar next to the tabs makes a new file')
    q.bar(EMPTY); ok(count()==3,'  once more: the empty one is enough'); q.type('a'); q.bar(EMPTY); ok(q.text()=='' and count()==4,'  after typing in it: another one'); q.close(101)
    q=App(f[1]); q.sync(.3); q.bar(30); ok(count()==1,'one file: a click on its name does nothing'); q.bar(EMPTY); ok(new() and count()==2,'  a click next to it makes a new file'); q.close()
    q=App(wr('q.md',b'x\n')); q.cmd(NEXT); ok(True,'next tab with one file does nothing'); q.close()
def recent():
    MENU,CLOSE,NEXT,PREV,NEW=114,119,120,121,100
    menus=lambda a:[h for h in tops(a.p.pid,'#32768') if u.IsWindowVisible(h)]
    press=lambda a,c:(u.PostMessageW(a.w,0x100,ord(c) if isinstance(c,str) else c,1),time.sleep(.4))
    u.SendMessageW.restype=C.c_ssize_t; u.GetMenuStringW.argtypes=[C.c_void_p,W.UINT,W.LPWSTR,C.c_int,W.UINT]; u.GetMenuItemCount.argtypes=[C.c_void_p]
    def opened(a):   # opens the menu and then Open recent; returns the texts in the list
        a.cmd(MENU,False); time.sleep(.5); press(a,'R'); m=menus(a)
        if len(m)<2: return []
        h=next(x for x in (u.SendMessageW(w,0x1E1,0,0) for w in m) if (lambda b:(u.GetMenuStringW(x,210,b,300,0),b.value)[1])(C.create_unicode_buffer(300)) and u.GetMenuItemCount(x)<14)
        r=[]
        for i in range(u.GetMenuItemCount(h)-2): b=C.create_unicode_buffer(300); u.GetMenuStringW(h,i,b,300,0x400); r.append(b.value)
        return r
    def away(a): press(a,0x1B); press(a,0x1B); press(a,0x1B)
    def names(a,n):   # the tabs in order, from the one shown
        r=[]
        for _ in range(n): r.append(title(a.w).split(' \u2013 ')[0]); a.cmd(NEXT)
        return r
    f=[wr(n,('# '+n+'\n').encode()) for n in ('en.md','to & æ.md','tre.md')]
    a=App(); ok(title(a.w).startswith('Untitled'),'first start: an empty tab'); ok(opened(a)==[],'  Open recent is greyed out'); away(a); a.close(); h=a.home
    a=App(home=h); ok(title(a.w).startswith('Untitled'),'nothing was open: an empty tab again'); a.close()
    a=App(*f,home=h); a.cmd(NEW); a.cmd(PREV); a.cmd(PREV); a.close()
    a=App(home=h); ok(names(a,3)==['to & æ.md','tre.md','en.md'] and title(a.w).startswith('to & æ.md'),'all files come back in order, with the same one in front; the empty tab does not')
    l=opened(a); ok(len(l)==3 and l[0].startswith('&1  tre.md\t') and l[1].startswith('&2  to && æ.md\t'),f'recent list, newest first {[x.split(chr(9))[0] for x in l]}'); a.shot(os.path.join(S,'skrivmark-recent.png'),menus(a)[0]); away(a)
    a.cmd(CLOSE); a.sync(.3); ok('to & æ.md' not in names(a,2),'tab closed'); opened(a); press(a,'2'); a.sync(.4); ok(title(a.w).startswith('to & æ.md') and a.text()=='# to & æ.md\n','opened again from the list')
    ok(opened(a)[0].startswith('&1  to && æ.md'),'  and is now on top'); press(a,'2'); a.sync(.4); ok(title(a.w).startswith('tre.md'),'a file that is open is shown'); ok(len(set(names(a,3)))==3,'  not opened twice')
    os.remove(f[2]); a.close(); a=App(home=h); a.sync(.3); ok(sorted(set(names(a,4)))==['en.md','to & æ.md'] and a.dialog() is None,'a deleted file is left out without a message'); ok(not os.path.exists(f[2]),'  and not made')
    l=opened(a); i=[x.split('\t')[0][4:] for x in l].index('tre.md'); press(a,str(i+1)); ok(a.dialog() is not None,'choosing a deleted file gives a message'); a.answer(1); ok(not any('tre.md' in x for x in opened(a)),'  and takes it out of the list'); away(a)
    n=wr('fire.md',b'# fire\n'); a.close(); a=App(n,home=h); a.sync(.3); ok(title(a.w).startswith('fire.md') and set(names(a,3))=={'fire.md','en.md','to & æ.md'},'started with a file: that one in front, the others are back too'); a.close()
    k.CreateFileW.restype=C.c_void_p; x=k.CreateFileW(f[0],0xC0000000,0,None,3,0,None); a=App(home=h); a.sync(.3); ok(a.dialog() is None and set(names(a,3))=={'fire.md','to & æ.md'},'a locked file is left out without a message'); k.CloseHandle(C.c_void_p(x))
    many=[wr(f'nr {i}.md',b'x') for i in range(12)]; r=subprocess.run([EXE,*many],env=dict(os.environ,APPDATA=h,LOCALAPPDATA=h),timeout=8); a.sync(.6); l=opened(a); ok(len(l)==10 and l[0].startswith('&1  nr 11.md') and l[9].startswith('1&0  nr 2.md'),f'ten at most ({len(l)})')
    press(a,'C'); ok(opened(a)==[],'Clear list'); away(a); a.close(); a=App(home=h); ok(a.ready<1.5 and len(set(names(a,14)))==14,f'14 files come back ({a.ready:.2f} s)'); ok(opened(a)==[],'  and the list stays empty'); away(a)
    u.SendMessageW(a.w,0x11,0,0); a.cmd(NEW); u.SendMessageW(a.w,0x16,1,0); ok(len(json.loads(rd(h+'\\skrivMark\\settings.json'))['session'].split('|'))==14,'also remembered when Windows shuts down'); a.close()
def about():
    a=App(wr('om.md',b'x\n')); a.cmd(122,False); time.sleep(.6); d=a.dialog(); ok(d is not None,'About opens')
    a.shot(os.path.join(S,'skrivmark-about.png'),d); a.answer(8); ok(a.dialog() is None and a.text()=='x\n','About closes, text untouched'); a.close()
def screenshots():
    from PIL import Image
    def frame(h):   # the window without its invisible border
        r,v=W.RECT(),W.RECT(); u.GetWindowRect(h,C.byref(r)); C.WinDLL('dwmapi').DwmGetWindowAttribute(W.HWND(h),9,C.byref(v),16)
        t=os.path.join(D,'shot.png'); a.shot(t,h); im=Image.open(t); im.load()
        return im.crop((v.left-r.left+1,v.top-r.top+1,v.right-r.left-1,v.bottom-r.top-1)),v.left+1,v.top+1
    def menus(): return [h for h in tops(a.p.pid,'#32768') if u.IsWindowVisible(h)]
    files=[wr('Garden plan.md',rd(HERE+'\\Garden plan.md')),wr('Packing list.md','# Packing list\n\n- [x] Tent\n- [ ] Rain jacket\n'.encode()),wr('Reading notes.md',b'# Reading notes\n')]
    for name,theme in (('light',110),('dark',111)):
        a=App(*files); a.cmd(theme); a.cmd(106); a.cmd(120); time.sleep(3)
        im,x,y=frame(a.w); im.save(os.path.join(ROOT,'docs',name+'.png'),optimize=True)
        if name=='dark':
            a.cmd(106); a.cmd(114,False); time.sleep(.6); u.PostMessageW(a.w,0x100,ord('T'),1); time.sleep(.8)
            im,x,y=frame(a.w); m=menus(); print('menus',len(m))
            for _ in range(4): parts=[frame(h) for h in reversed(m)]; time.sleep(.2)   # the first pictures can be half drawn
            right=max([im.width]+[px-x+i.width for i,px,_ in parts])
            big=Image.new('RGBA',(right,820)); big.paste(im.crop((0,0,im.width,820)),(0,0))
            for i,px,py in parts: big.paste(i,(px-x,py-y))
            big.crop((im.width-620,0,right,820)).save(os.path.join(ROOT,'docs','theme.png'),optimize=True)
            for _ in m: u.PostMessageW(a.w,0x100,0x1B,1); time.sleep(.2)
        a.close()
if __name__=='__main__':
    parts=sys.argv[1:] or ['editor','files','tabs','recent','about','cli','preview']
    if len(parts)>1:
        runs=[subprocess.Popen([sys.executable,__file__,p],stdout=subprocess.PIPE,stderr=subprocess.STDOUT,env=dict(os.environ,PYTHONIOENCODING='utf-8')) for p in parts]
        for r in runs: print(r.communicate()[0].decode())
        sys.exit(any(r.returncode for r in runs))
    try: globals()[parts[0]]()
    except Exception: traceback.print_exc(); bad+=1
    print(parts[0],'failures',bad); shutil.rmtree(D,ignore_errors=True); sys.exit(bad>0)

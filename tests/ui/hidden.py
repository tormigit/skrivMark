"""Runs a test on its own hidden desktop: no window is shown, and nothing takes the focus.
Usage: python tests/ui/hidden.py ui_tests.py editor files ...
"""
import ctypes as C, ctypes.wintypes as W, os, subprocess, sys
u=C.WinDLL('user32',use_last_error=True); k=C.WinDLL('kernel32',use_last_error=True)
class Startup(C.Structure):
    _fields_=[('cb',W.DWORD),('reserved',W.LPWSTR),('desktop',W.LPWSTR),('title',W.LPWSTR)]+[(n,W.DWORD) for n in 'x y w h cw ch fill flags'.split()]+[('show',W.WORD),('n',W.WORD),('p',C.c_void_p),('i',W.HANDLE),('o',W.HANDLE),('e',W.HANDLE)]
class Process(C.Structure): _fields_=[('process',W.HANDLE),('thread',W.HANDLE),('pid',W.DWORD),('tid',W.DWORD)]
u.CreateDesktopW.restype=C.c_void_p; u.CreateDesktopW.argtypes=[W.LPCWSTR,C.c_void_p,C.c_void_p,W.DWORD,W.DWORD,C.c_void_p]
k.GetStdHandle.restype=W.HANDLE; k.WaitForSingleObject.argtypes=[W.HANDLE,W.DWORD]; k.GetExitCodeProcess.argtypes=[W.HANDLE,C.c_void_p]; k.SetHandleInformation.argtypes=[W.HANDLE,W.DWORD,W.DWORD]
name=f'skrivmark-tests-{os.getpid()}'; desktop=u.CreateDesktopW(name,None,None,0,0x10000000,None)
if not desktop: raise C.WinError(C.get_last_error())
s=Startup(cb=C.sizeof(Startup),desktop=name,flags=0x100,i=k.GetStdHandle(-10&0xffffffff),o=k.GetStdHandle(-11&0xffffffff),e=k.GetStdHandle(-12&0xffffffff)); p=Process()
for h in (s.i,s.o,s.e): k.SetHandleInformation(h,1,1)
here=os.path.dirname(os.path.abspath(__file__)); os.environ.setdefault('PYTHONIOENCODING','utf-8')
line=C.create_unicode_buffer(subprocess.list2cmdline([sys.executable,os.path.join(here,sys.argv[1]),*sys.argv[2:]]))
if not k.CreateProcessW(None,line,None,None,True,0,None,None,C.byref(s),C.byref(p)): raise C.WinError(C.get_last_error())
k.WaitForSingleObject(p.process,0xffffffff); code=W.DWORD(); k.GetExitCodeProcess(p.process,C.byref(code)); sys.exit(code.value)

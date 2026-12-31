# Starts a program in a Windows job where each process gets so many MB.
import ctypes, subprocess, sys
from ctypes import wintypes as w
class Basic(ctypes.Structure): _fields_ = [("a", ctypes.c_int64), ("b", ctypes.c_int64), ("LimitFlags", w.DWORD), ("c", ctypes.c_size_t), ("d", ctypes.c_size_t), ("e", w.DWORD), ("f", ctypes.c_size_t), ("g", w.DWORD), ("h", w.DWORD)]
class Extended(ctypes.Structure): _fields_ = [("Basic", Basic), ("Io", ctypes.c_uint64 * 6), ("ProcessMemoryLimit", ctypes.c_size_t), ("JobMemoryLimit", ctypes.c_size_t), ("x", ctypes.c_size_t), ("y", ctypes.c_size_t)]
k = ctypes.WinDLL("kernel32", use_last_error=True); k.CreateJobObjectW.restype = w.HANDLE
k.SetInformationJobObject.argtypes = [w.HANDLE, ctypes.c_int, ctypes.c_void_p, w.DWORD]; k.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
job = k.CreateJobObjectW(None, None); e = Extended(); e.Basic.LimitFlags = 0x100; e.ProcessMemoryLimit = int(sys.argv[1]) << 20
if not k.SetInformationJobObject(job, 9, ctypes.byref(e), ctypes.sizeof(e)): sys.exit("no limit")
p = subprocess.Popen(sys.argv[2:], creationflags=4)  # suspended
if not k.AssignProcessToJobObject(job, int(p._handle)): sys.exit("no job")
ctypes.WinDLL("ntdll").NtResumeProcess(w.HANDLE(int(p._handle)))
sys.exit(p.wait() & 0xFFFFFFFF if p.returncode in (0, 1, 2) else 99)

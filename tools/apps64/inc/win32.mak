# win32.mak of the ARM64 kit (tools/apps64): the macros of the Win32 SDK's win32.mak that makefiles of the NT
# SDKs use ($(cc), $(cflags), $(cvarsmt), $(guilibsmt), $(conflags) ...), for XP on ARM64. Every run-time variant
# is msvcrt.dll (the kit's CL already says -MD): -MT asks for libcmt.lib, which the kit does not link.
!IFNDEF _WIN32_MAK_
_WIN32_MAK_ = 1
CPU = ARM64
!IFNDEF APPVER
APPVER = 5.01
!ENDIF
cc     = cl
rc     = rc
link   = link
implib = lib
cvtres = REM no cvtres needed: link takes .res files
hc     = REM no help compiler
ccommon = -c -W3 -DCRTAPI1=_cdecl -DCRTAPI2=_cdecl -nologo
cflags  = $(ccommon) -D_ARM64_=1 -D_WINNT -D_WIN32_WINNT=0x0501 -DWINVER=0x0501
scall   =
!IFDEF NODEBUG
cdebug = -O2
ldebug = /RELEASE
!ELSE
cdebug = -Z7 -Od
ldebug = -debug
!ENDIF
linkdebug = $(ldebug)
cvars      = -DWIN32 -D_WIN32
cvarsmt    = $(cvars) -D_MT -MD
cvarsdll   = $(cvars) -D_MT -D_DLL -MD
cvarsmtdll = $(cvarsdll)
rcflags = /r
rcvars  = -DWIN32 -D_WIN32 -DWINVER=0x0501
lflags  = /INCREMENTAL:NO /RELEASE /NOLOGO
conlflags = $(lflags) -subsystem:console
guilflags = $(lflags) -subsystem:windows
dlllflags = $(lflags) -entry:_DllMainCRTStartup -dll
savlflags = $(lflags) -subsystem:windows -entry:mainCRTStartup
conflags  = $(conlflags)
guiflags  = $(guilflags)
DLLENTRY =
libc    = msvcrt.lib oldnames.lib
libcmt  = msvcrt.lib oldnames.lib
libcdll = msvcrt.lib oldnames.lib
winsocklibs = ws2_32.lib mswsock.lib
baselibs   = kernel32.lib $(winsocklibs) advapi32.lib
winlibs    = $(baselibs) user32.lib gdi32.lib comdlg32.lib winspool.lib
conlibs    = $(libc) $(baselibs)
conlibsmt  = $(libcmt) $(baselibs)
conlibsdll = $(libcdll) $(baselibs)
guilibs    = $(libc) $(winlibs)
guilibsmt  = $(libcmt) $(winlibs)
guilibsdll = $(libcdll) $(winlibs)
olelibs    = ole32.lib uuid.lib oleaut32.lib $(guilibs)
olelibsmt  = $(olelibs)
olelibsdll = $(olelibs)
!ENDIF

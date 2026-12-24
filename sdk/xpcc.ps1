# xpcc.ps1: compile and link a program for the ARM64 port (PiXP64) with Visual Studio's C++ tools
# for ARM64 and the SDK (build-sdk.ps1): the headers of the compiler and of its Windows SDK, the
# libraries of the SDK, the C run-time of the system (msvcrt.dll, through xpcrt.lib).
#
# Usage:  xpcc [-o OUT] [-windows] [-unicode] [-dll] [-D...] [-I...] [-O...] SOURCE... [LIBRARY.lib...]
#   -o OUT      the image (the first source with .exe, or .dll, by default)
#   -windows    a windowed program (WinMain); a console program (main) otherwise
#   -unicode    wmain or wWinMain, and UNICODE defined
#   -dll        a DLL (DllMain); exports by __declspec(dllexport) or a .def among the sources
# A .rc among the sources is compiled with the resource compiler. The libraries always linked:
# kernel32 user32 gdi32 advapi32 shell32 ole32 oleaut32 comctl32 comdlg32 uuid; name others of the
# SDK after the sources (winmm.lib). PIXP64_SDK names the SDK when this script is not in its bin.
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'vsenv.ps1')

$sdk = $env:PIXP64_SDK
if (-not $sdk) { $sdk = Split-Path $PSScriptRoot -Parent }
$libdir = Join-Path $sdk 'lib\arm64'
if (-not (Test-Path (Join-Path $libdir 'xpcrt.lib'))) { Write-Host "xpcc: no SDK in $sdk (build-sdk.ps1 makes it; PIXP64_SDK names it)"; exit 1 }

$out = $null; $sub = 'console'; $uni = $false; $dll = $false; $def = $null
$cflags = @(); $srcs = @(); $libs = @(); $rcs = @()
for ($i = 0; $i -lt $args.Count; $i++) {
    $a = [string]$args[$i]
    switch -Regex -CaseSensitive ($a) {
        '^-o$' { $i++; $out = [string]$args[$i]; break }
        '^-windows$' { $sub = 'windows'; break }
        '^-unicode$' { $uni = $true; break }
        '^-dll$' { $dll = $true; break }
        '^[-/](D|I|O|W|std:|EH|G|Z|F|U)' { $cflags += $a; break }
        '\.(lib|res|obj)$' { $libs += $a; break }
        '\.def$' { $def = $a; break }
        '\.rc$' { $rcs += $a; break }
        default { $srcs += $a }
    }
}

if ($srcs.Count -eq 0) { Get-Content $PSCommandPath | Select-Object -Skip 4 -First 10 | ForEach-Object { Write-Host ($_ -replace '^# ?', '') }; exit 1 }
if (-not $out) { $out = [System.IO.Path]::GetFileNameWithoutExtension($srcs[0]) + $(if ($dll) { '.dll' } else { '.exe' }) }
Enter-PixpVs

$tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("xpcc" + [System.Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $tmp | Out-Null
try {
    if ($uni) { $cflags += @('-DUNICODE', '-D_UNICODE') }
    $objs = @()
    foreach ($s in $srcs) {
        $o = Join-Path $tmp (($s -replace '[\\/:.]', '_') + '.obj')
        # (the static run-time model, so that the headers declare nothing an import; no code of that
        # run-time is linked. Statics of functions are not made thread-safe: that needs Windows Vista)
        & cl.exe -nologo -c -MT -O2 -EHsc '-Zc:threadSafeInit-' -D_WIN32_WINNT=0x0501 -DWINVER=0x0501 @cflags "-Fo$o" $s
        if ($LASTEXITCODE -ne 0) { exit 1 }
        $objs += $o
    }

    foreach ($r in $rcs) {
        $o = Join-Path $tmp (($r -replace '[\\/:.]', '_') + '.res')
        & rc.exe -nologo -D_WIN32_WINNT=0x0501 "-fo$o" $r
        if ($LASTEXITCODE -ne 0) { exit 1 }
        $objs += $o
    }

    $entry = if ($dll) { '_DllMainCRTStartup' } elseif ($sub -eq 'console') { if ($uni) { 'wmainCRTStartup' } else { 'mainCRTStartup' } } else { if ($uni) { 'wWinMainCRTStartup' } else { 'WinMainCRTStartup' } }
    $lflags = @('-nologo', '-machine:arm64', '-nodefaultlib', "-entry:$entry", "-out:$out")
    if ($dll) { $lflags += @('-dll', '-subsystem:windows') } else { $lflags += "-subsystem:$sub" }
    if ($def) { $lflags += "-def:$def" }
    # (the libraries of the SDK first; the C++ standard library is the compiler's own, static)
    $env:LIB = "$libdir;$env:LIB"
    & link.exe @lflags @objs @libs libcpmt.lib xpcrt.lib msvcrt.lib kernel32.lib user32.lib gdi32.lib advapi32.lib shell32.lib ole32.lib oleaut32.lib comctl32.lib comdlg32.lib uuid.lib
    if ($LASTEXITCODE -ne 0) { exit 1 }
    # (the subsystem and operating system version of XP: the linker writes 6.02 at least for ARM64)
    $stamp = Join-Path $PSScriptRoot 'xpsubsys.ps1'
    if (-not (Test-Path $stamp)) { $stamp = Join-Path $PSScriptRoot 'vs2017\xpsubsys.ps1' }
    & $stamp $out
    Write-Host "xpcc: $out"
} finally {
    Remove-Item -Recurse -Force -ErrorAction SilentlyContinue $tmp
}

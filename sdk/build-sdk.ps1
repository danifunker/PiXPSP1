# build-sdk.ps1 [-Out DIR]: make the SDK for programs of the ARM64 port (PiXP64) on a Windows
# machine with Visual Studio's C++ tools for ARM64, from the files of this directory alone:
#
#   DIR\lib\arm64     the import libraries of the system DLLs (from the definition files of
#                     defs\arm64), xpcrt.lib (crt: the startup code and what the headers of the
#                     compiler expect on top of msvcrt.dll of the system), and uuid.lib of the
#                     Windows SDK of the compiler
#   DIR\bin           xpcc.cmd (xpcc.ps1: compile, link and give the image the version of XP)
#
# It is what build/make-xpsdk.sh does in the build of the port, with the same options; the SDK
# action (action.yml) runs it on a runner of GitHub Actions. DIR is obj\sdk beside this directory
# by default. See README.md.
param([string]$Out = (Join-Path $PSScriptRoot '..\obj\sdk'))
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'vsenv.ps1')
Enter-PixpVs

$S = $PSScriptRoot
$Out = [System.IO.Path]::GetFullPath($Out)
$lib = Join-Path $Out 'lib\arm64'
$obj = Join-Path $Out 'obj'
$bin = Join-Path $Out 'bin'
foreach ($d in @($lib, $obj, $bin)) { New-Item -ItemType Directory -Force -Path $d | Out-Null }

# xpcrt.lib: with the headers and options of the compiler as it comes, no checks of its own (-GS-),
# no name of a default library in its objects (-Zl), no function taken as an intrinsic one (-Oi-:
# it defines some the compiler knows)
$cf = @('-nologo', '-c', '-MT', '-O2', '-Oi-', '-GS-', '-Zl', '-W3', '-D_WIN32_WINNT=0x0501')
$failed = $false
$sources = @(Get-ChildItem (Join-Path $S 'crt\*.c'), (Join-Path $S 'crt\*.cpp'), (Join-Path $S 'crt\start\*.c'), (Join-Path $S 'crt\start\*.cpp'))
foreach ($f in $sources) {
    $eh = @(); if ($f.Extension -eq '.cpp') { $eh = @('-EHsc') }
    $log = & cl.exe @cf @eh "-Fo$obj\$($f.BaseName).obj" $f.FullName 2>&1
    if ($LASTEXITCODE -ne 0) { Write-Host "CC FAIL $($f.Name)"; $log | Select-String 'error|fatal' | Select-Object -First 6 | ForEach-Object { Write-Host $_ }; $failed = $true }
}

foreach ($f in Get-ChildItem (Join-Path $S 'crt\arm64\*.asm')) {
    # (the assembler sources use the macros of the Windows SDK, ksarm64.h: through the C preprocessor first)
    $i = Join-Path $obj "$($f.BaseName).i"
    & cl.exe -nologo -EP $f.FullName 2> (Join-Path $obj "$($f.BaseName).cpp.log") | Set-Content -Encoding ascii $i
    if ($LASTEXITCODE -ne 0) { Write-Host "CPP FAIL $($f.Name)"; Get-Content (Join-Path $obj "$($f.BaseName).cpp.log") | Select-Object -First 6 | ForEach-Object { Write-Host $_ }; $failed = $true; continue }
    $log = & armasm64.exe -nologo -o (Join-Path $obj "$($f.BaseName).obj") $i 2>&1
    if ($LASTEXITCODE -ne 0) { Write-Host "ASM FAIL $($f.Name)"; $log | Select-Object -First 6 | ForEach-Object { Write-Host $_ }; $failed = $true }
}

if ($failed) { throw "pixp64 SDK: xpcrt.lib was not made" }

# (its imports of msvcrt.dll, under names of its own: crt\msvcrt.def, and the one C++ name among them)
$def = Join-Path $obj 'msvcrt.def'
(Get-Content (Join-Path $S 'crt\msvcrt.def')) + (Get-Content (Join-Path $S 'crt\arm64\typeinfo.def')) | Set-Content -Encoding ascii $def
$log = & lib.exe -nologo -machine:arm64 "-def:$def" "-out:$obj\xpimp.lib" 2>&1
if ($LASTEXITCODE -ne 0) { $log | ForEach-Object { Write-Host $_ }; throw "pixp64 SDK: the imports of xpcrt.lib were not made" }
$objects = @(Get-ChildItem (Join-Path $obj '*.obj') | ForEach-Object { $_.FullName })
$log = & lib.exe -nologo "-out:$lib\xpcrt.lib" @objects "$obj\xpimp.lib" 2>&1
if ($LASTEXITCODE -ne 0) { $log | ForEach-Object { Write-Host $_ }; throw "pixp64 SDK: xpcrt.lib was not made" }
Write-Host "xpcrt.lib: $($objects.Count) objects"

# the import libraries of the system
$n = 0
foreach ($d in Get-ChildItem (Join-Path $S 'defs\arm64\*.def')) {
    $log = & lib.exe -nologo -machine:arm64 "-def:$($d.FullName)" "-out:$lib\$($d.BaseName).lib" 2>&1
    if ($LASTEXITCODE -ne 0) { Write-Host "LIB FAIL $($d.Name)"; $log | Select-String 'error|fatal' | Select-Object -First 3 | ForEach-Object { Write-Host $_ }; continue }
    Remove-Item -ErrorAction SilentlyContinue (Join-Path $lib "$($d.BaseName).exp")
    $n++
}

# uuid.lib (the identifiers of COM, data alone): that of the Windows SDK
$uuid = $null
foreach ($dir in ($env:LIB -split ';')) {
    if ($dir -and (Test-Path (Join-Path $dir 'uuid.lib'))) { $uuid = Join-Path $dir 'uuid.lib'; break }
}

if ($uuid) { Copy-Item $uuid (Join-Path $lib 'uuid.lib') } else { Write-Host "missing: uuid.lib of the Windows SDK (programs that name it will not link)" }
Write-Host "lib\arm64: $n import libraries"

# the tools
Copy-Item (Join-Path $S 'xpcc.ps1'), (Join-Path $S 'vsenv.ps1'), (Join-Path $S 'vs2017\xpsubsys.ps1') $bin
Set-Content -Encoding ascii (Join-Path $bin 'xpcc.cmd') "@powershell -NoProfile -ExecutionPolicy Bypass -File `"%~dp0xpcc.ps1`" %*"
Write-Host "pixp64 SDK: $Out"

# vsenv.ps1: the environment of the Visual C++ tools for ARM64 (cl, link, lib, armasm64 and the
# INCLUDE and LIB of the compiler and its Windows SDK), for the scripts of the SDK. Dot-source it
# and call Enter-PixpVs. Nothing is done where the tools are there already (a "Native Tools
# Command Prompt" for ARM64, or a step of a workflow that ran vcvarsall itself).
function Enter-PixpVs {
    $cl = Get-Command cl.exe -ErrorAction SilentlyContinue
    if ($cl -and $cl.Source -match '\\arm64\\cl\.exe$' -and $env:INCLUDE) { return }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (-not (Test-Path $vswhere)) { throw "pixp64 SDK: no Visual Studio found (vswhere.exe is not there)" }
    $vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.ARM64 -property installationPath
    if (-not $vs) { throw "pixp64 SDK: no Visual Studio with the C++ tools for ARM64 (component VC.Tools.ARM64)" }
    $bat = Join-Path $vs 'VC\Auxiliary\Build\vcvarsall.bat'
    if (-not (Test-Path $bat)) { throw "pixp64 SDK: $bat is not there" }

    # (the tools that run on this machine and make code for ARM64)
    $hostArch = if ($env:PROCESSOR_ARCHITECTURE -eq 'ARM64') { 'arm64' } else { 'x64_arm64' }
    $lines = & cmd.exe /c "`"$bat`" $hostArch > NUL 2>&1 && set"
    foreach ($line in $lines) {
        if ($line -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] }
    }

    $cl = Get-Command cl.exe -ErrorAction SilentlyContinue
    if (-not $cl) { throw "pixp64 SDK: vcvarsall.bat $hostArch gave no compiler" }
}

# xpsubsys.ps1 IMAGE [MAJOR MINOR]: write the operating system version and the subsystem version of a
# PE image (5.1, Windows XP, by default). The linker of today writes at least 6.02 for ARM, and
# Windows XP does not load an image that asks for a newer system than itself.
param([Parameter(Mandatory = $true)][string]$Image, [int]$Major = 5, [int]$Minor = 1)
$b = [System.IO.File]::ReadAllBytes($Image)
if ($b.Length -lt 0x100 -or $b[0] -ne 0x4D -or $b[1] -ne 0x5A) { Write-Error "$Image is not an image"; exit 1 }
$pe = [BitConverter]::ToInt32($b, 0x3C)
if ($b[$pe] -ne 0x50 -or $b[$pe + 1] -ne 0x45) { Write-Error "$Image has no PE header"; exit 1 }
$opt = $pe + 24
foreach ($at in @(40, 48)) {            # MajorOperatingSystemVersion, MajorSubsystemVersion (each with its minor)
    $b[$opt + $at] = [byte]($Major -band 0xFF); $b[$opt + $at + 1] = [byte]($Major -shr 8)
    $b[$opt + $at + 2] = [byte]($Minor -band 0xFF); $b[$opt + $at + 3] = [byte]($Minor -shr 8)
}
[System.IO.File]::WriteAllBytes($Image, $b)

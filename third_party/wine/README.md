# Files of Wine

The files here are part of [Wine](https://www.winehq.org/), release **11.0** (`VERSION`), copied from
its source archive (`https://dl.winehq.org/wine/source/11.0/wine-11.0.tar.xz`). Wine is free
software under the **GNU Lesser General Public License, version 2.1 or (at your option) any later
version**: see `LICENSE` and `COPYING.LIB`, and `AUTHORS` for who wrote it. Each file keeps its own
copyright notice. The licence of Wine covers these files and the modules built of them; it does not
change the terms of anything else in this repository.

The port uses Wine for system files that none of the Microsoft source trees has the source of. Each
is built as a library of its own, with the same exports as the original, by `build/make-winelib.sh`:

| Module | Built of | Stands in for |
| --- | --- | --- |
| `cabinet.dll` | `dlls/cabinet`, `libs/zlib` | the cabinet library |
| `jscript.dll` | `dlls/jscript` | the JScript engine |
| `vbscript.dll` | `dlls/vbscript` | the VBScript engine |
| `oleaut32.dll` | `dlls/oleaut32` | OLE Automation (no Microsoft tree has a source XP's images can use) |
| `usp10.dll` | `dlls/usp10` with `dlls/gdi32/uniscribe` | Uniscribe (no Microsoft tree has its source: 2003 has headers and a failure stub, Windows 2000 and NT 4.0 nothing). Wine has it inside gdi32; here it is a DLL of its own, as on XP (`patches/usp10-standalone.patch`) |
| `rsaenh.dll` | `dlls/rsaenh`, `libs/tomcrypt` | the RSA cryptographic provider (CryptAcquireContext of PROV_RSA_FULL; uxtheme checks the signature of a visual style through it). No Microsoft tree has one that builds: XP has `ds\win32\ntcrypto\rsaaes`, an orphan its `dirs` does not name, out of step with its own headers and without its delay-load stubs, and like NT 4.0's `ntcrypto\scp` it needs the engine library rsa32.lib, an x86 binary; Server 2003 and Windows 2000 have the headers only. advapi32 of the tree, built outside the build lab, takes a provider without the signature of Microsoft (`PROMISCUOUS_ADVAPI`, mergedcomponents\advapi32\sources). `InitializeCriticalSectionEx` is in `tools/wine/winecompat.c` |
| `msxml3.dll` | `dlls/msxml3`, `libs/xml2`, `libs/xslt` | MSXML 3.0, the XML parser, DOM, XSLT and XMLHTTP of the system (Help and Support, WMIC's formats, OOBE). No Microsoft tree has it: XP has the interface library of `enduser\stuff\msxml2` alone, Windows 2000 the source of the older msxml.dll (2.5). IE 7's URL objects (IUri), which it resolves every URL through and XP's urlmon lacks, are `tools/wine/winecompat-uri.c` |
| `msxml2.dll` | `dlls/msxml2` | MSXML 2.6: Wine's module, a forward of its classes to msxml3, which registers them |

libxml2 (`libs/xml2`) and libxslt (`libs/xslt`), which Wine carries and msxml3 is built of, are not Wine's
own: they are under the MIT licence of their authors, `libs/xml2/COPYING` and `libs/xslt/COPYING`, which
apply to them in place of Wine's.

## What is here

- `dlls/NAME`, `libs/NAME` — the sources of each module of `MODULES`, without its tests, and
  `dlls/winecrt0`, the start-up library every module of Wine links.
- `include/` — the headers of Wine those sources include, and only those.
- `gen/` — files that Wine's own tools generate from the sources above, kept here so that a build
  needs neither a tree of Wine nor its tools: the headers `widl` makes of the `.idl` files
  (`gen/include`), and for each module its parsers (`bison`), type libraries and registration
  resources (`gen/mod`).
- `patches/` — the changes the port makes to the files of Wine, each with its reason. They are
  already applied to the copies here; everything else is as Wine released it.

## Changes to Wine

| Patch | File | Change |
| --- | --- | --- |
| `jscript-arraybuf-align.patch` | `dlls/jscript/arraybuf.c` | `DECLSPEC_ALIGN(sizeof(double))` written as `DECLSPEC_ALIGN(8)`: Microsoft C takes no `sizeof` there |
| `asm-block-end.patch` | `include/wine/asm.h` | a line continuation missing in two macros, which left a brace alone in the file for a compiler that is not GNU C |
| `winecrt0-xp-registrar.patch` | `dlls/winecrt0/register.c` | the registrar a module registers itself through (its `DllRegisterServer`, the `WINE_REGISTRY` resources) taken from XP's `atl.dll` (`DllGetClassObject`, `CLSID_Registrar`) where there is no `atl100.dll`, as on XP: before, every module of Wine failed to register (80004002) |
| `oleaut32-regtypelib-filename.patch` | `dlls/oleaut32/typelib.c` | `LoadRegTypeLib` looks for a registered type library by its file name alone when the registered path does not load, as Microsoft's does (NT 4.0 `clutil.cxx`): XP's hives register `%SystemRoot%\system32\activeds.tlb` unexpanded, and ADSI's WinNT provider (Local Users and Groups) found no type library |
| `rsaenh-genkey-persist.patch` | `dlls/rsaenh/rsaenh.c` | `CryptGenKey` of a signature or exchange key pair writes the container at once, as Microsoft's provider does; Wine writes it only when the last handle of the container is released, which a service that holds its container until the machine shuts down (inetinfo: the keys of the metabase) never does, and after a restart IIS Admin ended with NTE_BAD_SIGNATURE (a board, 2026-11-30) |

What a module needs that the system here lacks (a few routines of newer C run-times and of newer
versions of Windows) is not patched into Wine but supplied beside it, in `tools/wine/winecompat.c`
and `tools/wine/winecompat.h`.

## Adding a module or moving to another release

1. `build/get-wine.sh` fetches the release named there into `src/wine` beside the NT trees, builds
   its `widl` and generates the headers.
2. Add the module to `MODULES` (and a patch to `patches/` if its sources need one).
3. `tools/wine-vendor.sh` rebuilds every module of `MODULES` from the whole tree and copies here
   what the builds read, then applies the patches.

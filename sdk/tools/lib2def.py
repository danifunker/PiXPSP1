#!/usr/bin/env python3
"""lib2def.py OUTDIR LIB...: write the module definition file of each import library.

An import library says, for each function or variable a program may import from a DLL, the name
the program uses, the name or number the DLL exports it by, and whether it is code or data. That
is all of it this tool writes down: OUTDIR/<lib name>.def, from which the librarian of any
Visual C++ makes the import library again (lib -def:NAME.def -machine:arm64 -out:NAME.lib). The
SDK of the port keeps these files (sdk/defs) in place of the libraries, so that it can be made
where the port itself is not built.

Members of a library that are code of its own (objects) are counted and reported, not written:
a library with such members is more than an import library.
"""
import os
import struct
import sys


def members(data):
    """The members of an archive: (name, content)."""
    if data[:8] != b'!<arch>\n':
        return
    at = 8
    names = b''
    while at + 60 <= len(data):
        header = data[at:at + 60]
        size = int(header[48:58])
        name = header[:16].rstrip()
        body = data[at + 60:at + 60 + size]
        at += 60 + size + (size & 1)
        if name == b'//':
            names = body
            continue
        if name in (b'/', b'/<HYBRIDMAP>/', b'/<ECSYMBOLS>/'):
            continue
        if name.startswith(b'/') and name[1:].isdigit():
            start = int(name[1:])
            name = names[start:names.index(b'\0', start)]
        yield name.rstrip(b'/').decode('latin-1'), body


def read(path):
    """The imports of a library: {dll: [(symbol, export name or None, ordinal or None, kind)]}, and its objects."""
    dlls = {}
    objects = 0
    for name, body in members(open(path, 'rb').read()):
        if len(body) >= 20 and body[:4] == b'\0\0\xff\xff':
            version, machine, stamp, size, hint, flags = struct.unpack_from('<HHIIHH', body, 4)
            strings = body[20:20 + size].split(b'\0')
            symbol = strings[0].decode('latin-1')
            dll = strings[1].decode('latin-1')
            kind = flags & 3
            how = (flags >> 2) & 7
            export = None
            ordinal = None
            if how == 0:
                ordinal = hint
            elif how == 4 and len(strings) > 2:
                export = strings[2].decode('latin-1')
            dlls.setdefault(dll, []).append((symbol, export, ordinal, kind))
        elif len(body) >= 20:
            # (the three members every import library has describe the DLL itself: its import descriptor,
            # the null descriptor and the null thunk; anything else is an object of the library's own)
            count = struct.unpack_from('<H', body, 2)[0]
            table, symbols = struct.unpack_from('<II', body, 8)
            text = body[table:table + symbols * 18] + body[table + symbols * 18:]
            if b'IMPORT_DESCRIPTOR' in text or b'NULL_THUNK_DATA' in text:
                continue
            objects += 1
    return dlls, objects


def main():
    out = sys.argv[1]
    os.makedirs(out, exist_ok=True)
    written = 0
    for path in sys.argv[2:]:
        base = os.path.basename(path)[:-4].lower()
        dlls, objects = read(path)
        if not dlls:
            print('%s: no imports (%d objects), not written' % (base, objects))
            continue
        if len(dlls) > 1:
            print('%s: imports of %d DLLs (%s), not written' % (base, len(dlls), ' '.join(sorted(dlls))))
            continue
        if objects:
            print('%s: %d objects of its own beside the imports' % (base, objects))
        (dll, entries), = dlls.items()
        lines = ['; %s: what a program imports from %s (made by sdk/tools/lib2def.py)' % (base + '.lib', dll),
                 'LIBRARY %s' % dll, 'EXPORTS']
        taken = set()
        for symbol, export, ordinal, kind in sorted(set(entries)):
            # (one name for a number: a second name of the same export has no line of its own)
            if ordinal is not None:
                if ordinal in taken:
                    print('%s: %s is a second name of number %d, left out' % (base, symbol, ordinal))
                    continue
                taken.add(ordinal)
            line = '    ' + symbol
            if export is not None:
                line += ' EXPORTAS ' + export
            if ordinal is not None:
                line += ' @%d NONAME' % ordinal
            if kind == 1:
                line += ' DATA'
            elif kind == 2:
                line += ' CONSTANT'
            lines.append(line)
        with open(os.path.join(out, base + '.def'), 'w', newline='\n') as f:
            f.write('\n'.join(lines) + '\n')
        written += 1
    print('%d definition files in %s' % (written, out))


if __name__ == '__main__':
    main()

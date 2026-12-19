#!/usr/bin/env python3
# peinfo.py: what the Wine parity checks need to know of a PE image, read from its headers and tables
# without any library: machine, file version (VS_FIXEDFILEINFO), exports (name and ordinal), and the DLLs
# it imports. For the port's images (ARM, ARM64) and Microsoft's (x86, x64) alike.
#   peinfo.py version IMAGE...     "IMAGE<TAB>MACHINE<TAB>a.b.c.d" a line
#   peinfo.py exports IMAGE        "ORDINAL<TAB>NAME" a line (NAME empty for an export by ordinal only)
#   peinfo.py imports IMAGE        the DLLs it imports (also delay loads), lower case, a line each
import struct, sys

MACHINES = {0x14c: "x86", 0x8664: "x64", 0x1c0: "arm", 0x1c4: "armnt", 0xaa64: "arm64", 0x200: "ia64"}

class PE:
    def __init__(self, path):
        self.d = open(path, "rb").read()
        d = self.d
        if d[:2] != b"MZ":
            raise ValueError("not an MZ image")
        pe = struct.unpack_from("<I", d, 0x3c)[0]
        if d[pe:pe + 4] != b"PE\0\0":
            raise ValueError("no PE header")
        self.machine, nsec, _, _, _, optsz, _ = struct.unpack_from("<HHIIIHH", d, pe + 4)
        opt = pe + 24
        magic = struct.unpack_from("<H", d, opt)[0]
        ddoff = opt + (96 if magic == 0x10b else 112)
        ndd = struct.unpack_from("<I", d, ddoff - 4)[0]
        self.dirs = [struct.unpack_from("<II", d, ddoff + 8 * i) for i in range(min(ndd, 16))]
        self.secs = []
        so = opt + optsz
        for i in range(nsec):
            name, vsize, va, rawsz, rawptr = struct.unpack_from("<8sIIII", d, so + 40 * i)
            self.secs.append((va, max(vsize, rawsz), rawptr, rawsz))

    def off(self, rva):
        for va, size, raw, rawsz in self.secs:
            if va <= rva < va + size:
                if rva - va >= rawsz:
                    return None
                return raw + rva - va
        return None

    def cstr(self, rva):
        o = self.off(rva)
        if o is None:
            return ""
        e = self.d.find(b"\0", o)
        return self.d[o:e].decode("latin-1")

    def exports(self):
        rva, size = self.dirs[0] if self.dirs else (0, 0)
        if not rva:
            return []
        o = self.off(rva)
        base, nfun, nnames, afun, anames, aords = struct.unpack_from("<IIIIII", self.d, o + 16)
        names = {}
        for i in range(nnames):
            nrva = struct.unpack_from("<I", self.d, self.off(anames) + 4 * i)[0]
            idx = struct.unpack_from("<H", self.d, self.off(aords) + 2 * i)[0]
            names[idx] = self.cstr(nrva)
        out = []
        for i in range(nfun):
            frva = struct.unpack_from("<I", self.d, self.off(afun) + 4 * i)[0]
            if frva or i in names:
                out.append((base + i, names.get(i, "")))
        return out

    def imports(self):
        out = []
        for di, step, nameoff in ((1, 20, 12), (13, 32, 4)):
            if len(self.dirs) <= di or not self.dirs[di][0]:
                continue
            o = self.off(self.dirs[di][0])
            while o is not None:
                ent = self.d[o:o + step]
                if len(ent) < step or ent == b"\0" * step:
                    break
                nrva = struct.unpack_from("<I", ent, nameoff)[0]
                if nrva:
                    out.append(self.cstr(nrva).lower())
                o += step
        return out

    def version(self):
        i = self.d.find(struct.pack("<I", 0xfeef04bd))
        if i < 0:
            return ""
        ms, ls = struct.unpack_from("<II", self.d, i + 8)
        return "%d.%d.%d.%d" % (ms >> 16, ms & 0xffff, ls >> 16, ls & 0xffff)

def main():
    if len(sys.argv) < 3:
        sys.exit("usage: peinfo.py version|exports|imports IMAGE...")
    cmd = sys.argv[1]
    for path in sys.argv[2:]:
        try:
            pe = PE(path)
        except Exception as e:
            print("%s\t?\t%s" % (path, e))
            continue
        if cmd == "version":
            print("%s\t%s\t%s" % (path, MACHINES.get(pe.machine, hex(pe.machine)), pe.version()))
        elif cmd == "exports":
            for ordinal, name in pe.exports():
                print("%d\t%s" % (ordinal, name))
        elif cmd == "imports":
            for name in pe.imports():
                print(name)
        else:
            sys.exit("unknown command " + cmd)

if __name__ == "__main__":
    main()

#!/usr/bin/env python3
# probe.py: are four ports of a guest (445, 139, 135 and 8080, forwarded by QEMU to 10446, 10139, 10135 and 18080 of the
# host) reachable from outside it? For the tests of the PiXP Firewall. slirp accepts the connection of the host at once,
# so only an answer to real protocol data shows that the guest let the connection in: OPEN, blocked (no answer), closed.
SMB = b'\x00\x00\x00\x2f' + b'\xffSMB\x72' + b'\0'*4 + b'\x18\x01\x20' + b'\0'*12 + b'\0\0\xff\xfe\0\0\0\0' + b'\0' + b'\x0c\x00' + b'\x02NT LM 0.12\0'
def nbname(n, t): 
    s = (n.ljust(15) + chr(t)).encode()
    return b'\x20' + b''.join(bytes([0x41 + (c >> 4), 0x41 + (c & 15)]) for c in s) + b'\0'
NBSS = (lambda p: b'\x81\x00' + len(p).to_bytes(2, 'big') + p)(nbname('*SMBSERVER', 0x20) + nbname('PROBE', 0))
RPC = bytes.fromhex('05000b03100000004800000001000000b810b810000000000100000000000100c4fefc9960521b10bbcb00aa0021347a00000000045d888aeb1cc9119fe808002b10486002000000')
def probe(port, data):
    try:
        s = socket.create_connection(('127.0.0.1', port), 5); s.settimeout(6); s.sendall(data)
        r = s.recv(64); s.close()
        return 'OPEN' if r else 'closed'
    except socket.timeout: return 'blocked'
    except OSError as e: return 'closed(%s)' % e.__class__.__name__
print(' '.join('%s=%s' % (n, probe(p, d)) for n, p, d in (("445", 10446, SMB), ("139", 10139, NBSS), ("135", 10135, RPC), ("8080", 18080, b"hi\r\n"))))

// test.c: what clang makes of a cast that is assigned to or whose address is taken, as Microsoft's compiler has it
// (build/toolchains/clang/llvm-msvc-lvalue-cast.patch). Exit 0: right; otherwise the number of the case. run.sh runs it.
typedef struct { long long Quad; void *Pointer; volatile int Number; } S;
int main(void)
{
    S s = { 1, 0, 5 }; char b[8], *p = b; register void *r = b; S *q = &s; void **a; int x = 7;
    (unsigned long long)s.Quad = 0xfffffffffffffff0ull; if (s.Quad != -16) return 1;
    (S *)s.Pointer = q; if (s.Pointer != q) return 2;
    (char *)r += 3; if (r != b + 3) return 3;
    (int *)p += 1; if (p != b + 4) return 4;
    ((char *)r)++; if (r != b + 4) return 5;
    (unsigned)s.Number -= 6; if (s.Number != -1) return 6;
    a = (void **)&(char *)s.Pointer; *a = 0; if (s.Pointer) return 7;
    (unsigned)(x) = (unsigned)x * 2; if (x != 14) return 8;
    (char *)(void *)p = b; if (p != b) return 9;
    /* an integer type smaller than the variable: its low part */
    s.Quad = 0x1111111122222222; (unsigned)s.Quad = 5; if (s.Quad != 0x1111111100000005) return 10;
    ((unsigned)s.Quad) &= ~1; (unsigned)s.Quad -= 8; if (s.Quad != 0x11111111fffffffc) return 11;
    s.Pointer = (void *)0x200000000; if (((unsigned)(unsigned long long)s.Pointer)-- != 0 || s.Pointer != (void *)0x2ffffffff) return 12;
    return 0;
}

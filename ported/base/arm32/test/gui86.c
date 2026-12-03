/*
 * arm!32: an x86 test program for what a dialog is measured with: the numbers user32.dll and gdi32.dll
 * give for the screen, the system font and the font of dialogs, and the size a dialog of a known template
 * comes out at. One line each on the standard output, to be compared with what an x86 Windows XP prints
 * (noted at each line).
 */
typedef struct { long l, t, r, b; } RECT;
typedef struct { long cx, cy; } SIZE;
typedef struct { long tmHeight, tmAscent, tmDescent, tmInternalLeading, tmExternalLeading, tmAveCharWidth, tmMaxCharWidth,
                 tmWeight, tmOverhang, tmDigitizedAspectX, tmDigitizedAspectY; unsigned char rest[12]; } TEXTMETRICA;
__declspec(dllimport) void *__stdcall GetStdHandle(unsigned n);
__declspec(dllimport) int __stdcall WriteFile(void *h, const void *b, unsigned n, unsigned *w, void *o);
__declspec(dllimport) void __stdcall ExitProcess(unsigned c);
__declspec(dllimport) void *__stdcall GetModuleHandleA(const char *n);
__declspec(dllimport) long __stdcall GetDialogBaseUnits(void);
__declspec(dllimport) int __stdcall GetSystemMetrics(int i);
__declspec(dllimport) void *__stdcall GetDC(void *w);
__declspec(dllimport) int __stdcall ReleaseDC(void *w, void *dc);
__declspec(dllimport) int __cdecl wsprintfA(char *b, const char *f, ...);
__declspec(dllimport) void *__stdcall CreateDialogIndirectParamA(void *inst, const void *t, void *parent, void *proc, long p);
__declspec(dllimport) int __stdcall GetClientRect(void *w, RECT *r);
__declspec(dllimport) int __stdcall GetWindowRect(void *w, RECT *r);
__declspec(dllimport) int __stdcall DestroyWindow(void *w);
__declspec(dllimport) void *__stdcall GetDlgItem(void *w, int id);
__declspec(dllimport) void *__stdcall CreateFontA(int h, int w, int e, int o, int wt, unsigned i, unsigned u, unsigned s, unsigned cs,
                                                  unsigned op, unsigned cp, unsigned q, unsigned pf, const char *face);
__declspec(dllimport) void *__stdcall SelectObject(void *dc, void *o);
__declspec(dllimport) int __stdcall GetTextMetricsA(void *dc, TEXTMETRICA *t);
__declspec(dllimport) int __stdcall GetTextExtentPoint32A(void *dc, const char *s, int n, SIZE *z);
__declspec(dllimport) int __stdcall DeleteObject(void *o);
__declspec(dllimport) void *__stdcall GetStockObject(int i);
__declspec(dllimport) int __stdcall GetDeviceCaps(void *dc, int i);
__declspec(dllimport) int __stdcall GetTextFaceA(void *dc, int n, char *b);

static void *out;
static void line(const char *s) { unsigned n = 0, w; while (s[n]) n++; WriteFile(out, s, n, &w, 0); }

/* a dialog template in memory: DS_SETFONT, 200 x 100 dialog units, "MS Shell Dlg" 8, one button 50 x 14 at 10,10 */
static const unsigned short tmpl[] = {
    0x0040 | 0x0080, 0x80c8, 0, 0,         /* style: DS_SETFONT | DS_MODALFRAME, WS_POPUP | WS_CAPTION | WS_SYSMENU */
    1, 0, 0, 200, 100,                     /* one control; x, y, cx, cy */
    0, 0, 't', 0,                          /* no menu, default class, title "t" */
    8, 'M','S',' ','S','h','e','l','l',' ','D','l','g', 0,
    0,                                     /* padding to a DWORD boundary */
    0x0000, 0x5001, 0, 0,                  /* style: WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON */
    10, 10, 50, 14, 1,                     /* x, y, cx, cy, id */
    0xffff, 0x0080, 'O', 'K', 0, 0         /* class button, text, no creation data */
};

static long __stdcall dlgproc(void *w, unsigned m, unsigned wp, long lp) { return 0; }

void __stdcall start(void)
{
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    char b[200], face[64];
    TEXTMETRICA tm;
    SIZE z;
    RECT r, c;
    void *dc, *f, *old, *d, *btn;
    long u;

    out = GetStdHandle((unsigned)-11);
    u = GetDialogBaseUnits();
    wsprintfA(b, "dialog base units %d x %d (XP: 8 x 16)\r\n", u & 0xffff, (u >> 16) & 0xffff); line(b);
    wsprintfA(b, "screen %d x %d, caption %d, frame %d, menu %d (XP: caption 26 themed or 19, frame 4, menu 20 or 19)\r\n",
              GetSystemMetrics(0), GetSystemMetrics(1), GetSystemMetrics(4), GetSystemMetrics(32), GetSystemMetrics(15)); line(b);
    dc = GetDC(0);
    wsprintfA(b, "dc %x, %d dots per inch (XP: 96)\r\n", (unsigned)dc, GetDeviceCaps(dc, 90)); line(b);
    tm.tmHeight = tm.tmAveCharWidth = -1;
    wsprintfA(b, "GetTextMetrics of the screen DC returns %d\r\n", GetTextMetricsA(dc, &tm)); line(b);
    GetTextFaceA(dc, 64, face);
    wsprintfA(b, "system font \"%s\": height %d, average width %d (XP: System, 16, 7)\r\n", face, tm.tmHeight, tm.tmAveCharWidth); line(b);
    f = CreateFontA(-11, 0, 0, 0, 400, 0, 0, 0, 1, 0, 0, 0, 0, "MS Shell Dlg");
    old = SelectObject(dc, f);
    GetTextMetricsA(dc, &tm);
    GetTextFaceA(dc, 64, face);
    GetTextExtentPoint32A(dc, alphabet, 52, &z);
    wsprintfA(b, "MS Shell Dlg 8 is \"%s\": height %d, average width %d, alphabet %d x %d (XP: Microsoft Sans Serif or Tahoma, 13, 5, 312 or 309 x 13)\r\n",
              face, tm.tmHeight, tm.tmAveCharWidth, z.cx, z.cy); line(b);
    SelectObject(dc, old);
    DeleteObject(f);
    ReleaseDC(0, dc);

    d = CreateDialogIndirectParamA(GetModuleHandleA(0), tmpl, 0, dlgproc, 0);
    if (d == 0) {
        line("CreateDialogIndirectParam FAILED\r\n");
    } else {
        GetClientRect(d, &c);
        GetWindowRect(d, &r);
        wsprintfA(b, "dialog of 200 x 100 units: client %d x %d, window %d x %d (XP: client 300 x 163)\r\n",
                  c.r, c.b, r.r - r.l, r.b - r.t); line(b);
        btn = GetDlgItem(d, 1);
        if (btn == 0) {
            line("the button was not created: FAILED\r\n");
        } else {
            GetWindowRect(btn, &c);
            wsprintfA(b, "button of 50 x 14 units at 10,10: %d x %d at %d,%d of the window (XP: 75 x 23)\r\n",
                      c.r - c.l, c.b - c.t, c.l - r.l, c.t - r.t); line(b);
        }
        DestroyWindow(d);
    }
    ExitProcess(0);
}

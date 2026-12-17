// captext.c: the caption text call of win32k, made from user mode. With a language pack loaded, win32k draws
// the text of an unthemed caption by calling ExtTextOutW in the process of the window (xxxClientExtTextOutW:
// ETO_CLIPPED, the caption rectangle, the caption font). On the ARM64 port those captions had no text
// (card 22, 2026-12-17). This makes the same call on a window DC and on a memory DC, with the caption font
// and with the GUI font, with and without ETO_IGNORELANGUAGE (which skips the language pack), and writes
// each result, the extent of the text and the number of pixels the call changed to captext.log beside it.
//   cl captext.c user32.lib gdi32.lib
#include <windows.h>
#include <stdio.h>

static FILE *g_Log;

static int Changed(HDC hdc, int cx, int cy, COLORREF bk)
{
    int x, y, n = 0;
    for (y = 0; y < cy; y++)
        for (x = 0; x < cx; x++)
            if (GetPixel(hdc, x, y) != bk)
                n++;
    return n;
}

static void Try(const char *what, HDC hdc, HFONT font, UINT options)
{
    static const WCHAR text[] = L"Untitled - Notepad";
    RECT rc = { 0, 0, 300, 24 };
    HBRUSH br = CreateSolidBrush(RGB(0, 0, 128));
    HFONT old = (HFONT)SelectObject(hdc, font);
    SIZE size = { 0, 0 };
    BOOL ext, ok;
    DWORD err;
    int n;

    FillRect(hdc, &rc, br);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(255, 255, 255));
    ext = GetTextExtentPoint32W(hdc, text, 18, &size);
    SetLastError(0);
    ok = ExtTextOutW(hdc, 2, 4, options, &rc, text, 18, NULL);
    err = GetLastError();
    GdiFlush();
    n = Changed(hdc, 300, 24, GetNearestColor(hdc, RGB(0, 0, 128)));
    fprintf(g_Log, "%-44s options %04x: ExtTextOutW %d error %lu, extent %d (%ld x %ld), pixels changed %d\n",
            what, options, ok, err, ext, size.cx, size.cy, n);
    fflush(g_Log);
    SelectObject(hdc, old);
    DeleteObject(br);
}

static LRESULT CALLBACK CapProcW(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    LRESULT r = DefWindowProcW(w, m, wp, lp);
    if (m == WM_GETTEXT && g_Log) {
        fprintf(g_Log, "  Unicode window: WM_GETTEXT wParam %lu -> %ld \"%ls\"\n", (unsigned long)wp, (long)r, r > 0 ? (WCHAR *)lp : L"");
        fflush(g_Log);
    }
    return r;
}

static LRESULT CALLBACK CapProcA(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    LRESULT r = DefWindowProcA(w, m, wp, lp);
    if (m == WM_GETTEXT && g_Log) {
        fprintf(g_Log, "  ANSI window: WM_GETTEXT wParam %lu -> %ld \"%s\"\n", (unsigned long)wp, (long)r, r > 0 ? (char *)lp : "");
        fflush(g_Log);
    }
    return r;
}

int main(void)
{
    NONCLIENTMETRICSW ncm;
    HFONT caption, gui = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    HWND wnd;
    HDC wdc, mdc;
    HBITMAP bmp;
    char path[MAX_PATH], *p;
    LOGFONTW lf;

    GetModuleFileNameA(NULL, path, MAX_PATH);
    p = strrchr(path, '.');
    strcpy(p ? p : path + strlen(path), ".log");
    g_Log = fopen(path, "w");
    if (!g_Log)
        return 1;
    ncm.cbSize = sizeof(ncm);
    SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(ncm), &ncm, 0);
    caption = CreateFontIndirectW(&ncm.lfCaptionFont);
    fprintf(g_Log, "caption font \"%ls\" height %ld weight %ld charset %d; language pack %s\n", ncm.lfCaptionFont.lfFaceName,
            ncm.lfCaptionFont.lfHeight, ncm.lfCaptionFont.lfWeight, ncm.lfCaptionFont.lfCharSet,
            GetModuleHandleA("lpk.dll") ? "loaded" : "not loaded");
    GetObjectW(gui, sizeof(lf), &lf);
    fprintf(g_Log, "GUI font \"%ls\" height %ld charset %d\n", lf.lfFaceName, lf.lfHeight, lf.lfCharSet);
    wnd = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"captext", WS_POPUP | WS_VISIBLE, 20, 200, 300, 24, NULL, NULL, NULL, NULL);
    UpdateWindow(wnd);
    wdc = GetWindowDC(wnd);
    mdc = CreateCompatibleDC(wdc);
    bmp = CreateCompatibleBitmap(wdc, 300, 24);
    SelectObject(mdc, bmp);
    fprintf(g_Log, "font language info: caption %08lx\n", (SelectObject(wdc, caption), GetFontLanguageInfo(wdc)));
    Try("window DC, caption font", wdc, caption, ETO_CLIPPED);
    Try("window DC, caption font, no language pack", wdc, caption, ETO_CLIPPED | ETO_IGNORELANGUAGE);
    Try("window DC, caption font, not clipped", wdc, caption, 0);
    Try("window DC, GUI font", wdc, gui, ETO_CLIPPED);
    Try("memory DC, caption font", mdc, caption, ETO_CLIPPED);
    Try("memory DC, caption font, no language pack", mdc, caption, ETO_CLIPPED | ETO_IGNORELANGUAGE);
    Try("memory DC, GUI font", mdc, gui, ETO_CLIPPED);
    //
    // The kernel's own caption drawing (xxxDrawCaptionTemp) on a rectangle of the window DC: DrawCaption, and
    // DrawCaptionTempW, which takes a font and a text.
    //
    {
        typedef BOOL (WINAPI *DCT)(HWND, HDC, const RECT *, HFONT, HICON, LPCWSTR, UINT);
        DCT temp = (DCT)GetProcAddress(GetModuleHandleA("user32.dll"), "DrawCaptionTempW");
        static const struct { const char *what; UINT flags; int cx; int font; } t[] = {
            { "DrawCaption active text", DC_ACTIVE | DC_TEXT, 300, 0 },
            { "DrawCaption active text gradient", DC_ACTIVE | DC_TEXT | 0x20, 300, 0 },
            { "DrawCaption inactive text", DC_TEXT, 300, 0 },
            { "DrawCaption active text small", DC_ACTIVE | DC_TEXT | DC_SMALLCAP, 300, 0 },
            { "DrawCaption active text icon gradient", DC_ACTIVE | DC_TEXT | DC_ICON | 0x20, 300, 0 },
            { "DrawCaption active text, narrow (ellipsis)", DC_ACTIVE | DC_TEXT, 60, 0 },
            { "DrawCaptionTemp caption font of mine", DC_ACTIVE | DC_TEXT, 300, 1 },
            { "DrawCaptionTemp GUI font", DC_ACTIVE | DC_TEXT, 300, 2 },
            { "DrawCaptionTemp no font, text given", DC_ACTIVE | DC_TEXT, 300, 3 },
        };
        HWND top = CreateWindowExW(WS_EX_TOPMOST, L"STATIC", L"Untitled - Notepad", WS_POPUP | WS_CAPTION | WS_VISIBLE, 20, 240, 300, 60, NULL, NULL, NULL, NULL);
        int i, x, y, white, other;
        COLORREF c, first;

        UpdateWindow(top);
        fprintf(g_Log, "caption height %d, small %d, edge %d, DrawCaptionTempW %s, text colour %06lx\n", GetSystemMetrics(SM_CYCAPTION),
                GetSystemMetrics(SM_CYSMCAPTION), GetSystemMetrics(SM_CXEDGE), temp ? "found" : "not found", GetSysColor(COLOR_CAPTIONTEXT));
        for (i = 0; i < (int)(sizeof(t) / sizeof(t[0])); i++) {
            RECT rc = { 0, 0, 0, 24 };
            HBRUSH br = CreateSolidBrush(RGB(0, 128, 0));
            RECT all = { 0, 0, 300, 24 };
            BOOL ok;
            DWORD err;

            rc.right = t[i].cx;
            FillRect(wdc, &all, br);
            DeleteObject(br);
            SetLastError(0);
            if (t[i].font == 0)
                ok = DrawCaption(top, wdc, &rc, t[i].flags);
            else
                ok = temp ? temp(top, wdc, &rc, t[i].font == 1 ? caption : t[i].font == 2 ? gui : NULL, NULL, L"Untitled - Notepad", t[i].flags) : FALSE;
            err = GetLastError();
            GdiFlush();
            first = GetPixel(wdc, 1, 1);
            for (white = other = 0, y = 0; y < 24; y++)
                for (x = 0; x < t[i].cx; x++) {
                    c = GetPixel(wdc, x, y);
                    if (c == GetNearestColor(wdc, GetSysColor(t[i].flags & DC_ACTIVE ? COLOR_CAPTIONTEXT : COLOR_INACTIVECAPTIONTEXT)))
                        white++;
                    else if (c != first)
                        other++;
                }
            fprintf(g_Log, "%-44s flags %04x: returned %d error %lu, text-coloured pixels %d, others differing from the corner %d\n",
                    t[i].what, t[i].flags, ok, err, white, other);
            fflush(g_Log);
            Sleep(700);
        }
    }
    //
    // Ordinary windows without a theme, whose frame the kernel draws: it asks the window for its text with
    // WM_GETTEXT (xxxGetWindowText). One of a Unicode class, one of an ANSI class; the procedure logs the
    // WM_GETTEXT it is sent and what DefWindowProc answered.
    //
    {
        typedef HRESULT (WINAPI *SWT)(HWND, LPCWSTR, LPCWSTR);
        HMODULE ux = LoadLibraryA("uxtheme.dll");
        SWT swt = ux ? (SWT)GetProcAddress(ux, "SetWindowTheme") : NULL;
        WNDCLASSW cw = { 0 };
        WNDCLASSA ca = { 0 };
        HWND w1, w2;
        MSG msg;
        DWORD end;
        WCHAR t[64];

        cw.lpfnWndProc = CapProcW; cw.lpszClassName = L"CapTestW"; cw.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); cw.hInstance = GetModuleHandleW(NULL);
        ca.lpfnWndProc = CapProcA; ca.lpszClassName = "CapTestA"; ca.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); ca.hInstance = GetModuleHandleA(NULL);
        RegisterClassW(&cw);
        RegisterClassA(&ca);
        w1 = CreateWindowExW(WS_EX_TOPMOST, L"CapTestW", L"Unicode window title", WS_OVERLAPPEDWINDOW, 330, 200, 290, 70, NULL, NULL, cw.hInstance, NULL);
        w2 = CreateWindowExA(WS_EX_TOPMOST, "CapTestA", "ANSI window title", WS_OVERLAPPEDWINDOW, 330, 280, 290, 70, NULL, NULL, ca.hInstance, NULL);
        if (swt) { swt(w1, L" ", L" "); swt(w2, L" ", L" "); }
        ShowWindow(w1, SW_SHOW);
        ShowWindow(w2, SW_SHOW);
        fprintf(g_Log, "unthemed windows shown (SetWindowTheme %s); InternalGetWindowText of the Unicode one: %d\n", swt ? "called" : "not found",
                InternalGetWindowText(w1, t, 64));
        {
            static const struct { const char *what; UINT flags; } v[] = {
                { "text", DC_ACTIVE | DC_TEXT }, { "text icon", DC_ACTIVE | DC_TEXT | DC_ICON },
                { "text gradient", DC_ACTIVE | DC_TEXT | 0x20 }, { "text icon gradient", DC_ACTIVE | DC_TEXT | DC_ICON | 0x20 },
                { "text icon gradient buttons", DC_ACTIVE | DC_TEXT | DC_ICON | 0x20 | 0x1000 }, { "text small", DC_ACTIVE | DC_TEXT | DC_SMALLCAP },
            };
            HWND ws[3]; int k, i, x, y, n;
            ws[0] = w1; ws[1] = w2; ws[2] = wnd;
            for (k = 0; k < 3; k++)
                for (i = 0; i < (int)(sizeof(v) / sizeof(v[0])); i++) {
                    RECT rc = { 0, 0, 300, 24 };
                    HBRUSH br = CreateSolidBrush(RGB(0, 128, 0));
                    BOOL ok;
                    FillRect(wdc, &rc, br); DeleteObject(br);
                    ok = DrawCaption(ws[k], wdc, &rc, v[i].flags);
                    GdiFlush();
                    for (n = 0, y = 0; y < 24; y++) for (x = 0; x < 300; x++) if (GetPixel(wdc, x, y) == GetNearestColor(wdc, GetSysColor(COLOR_CAPTIONTEXT))) n++;
                    fprintf(g_Log, "DrawCaption of the %s window, %-28s flags %04x: returned %d, text-coloured pixels %d\n",
                            k == 0 ? "Unicode unthemed" : k == 1 ? "ANSI unthemed" : "popup STATIC", v[i].what, v[i].flags, ok, n);
                    fflush(g_Log);
                }
            fprintf(g_Log, "GetWindowTextW of the Unicode one: %d; SendMessageW WM_GETTEXT: %ld; WM_GETTEXTLENGTH: %ld\n", GetWindowTextW(w1, t, 64),
                    (long)SendMessageW(w1, WM_GETTEXT, 64, (LPARAM)t), (long)SendMessageW(w1, WM_GETTEXTLENGTH, 0, 0));
            fflush(g_Log);
        }
        for (end = GetTickCount() + 6000; GetTickCount() < end; ) {
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
            Sleep(50);
        }
    }
    fclose(g_Log);
    return 0;
}

/*
 * A test of a windowed program: a window with a line of text and a button that closes it.
 */
#include <windows.h>
#include <stdio.h>

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        CreateWindowW(L"BUTTON", L"Close", WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON, 20, 60, 90, 28, hwnd, (HMENU)IDOK,
                      ((CREATESTRUCTW *)lp)->hInstance, NULL);
        return 0;

    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) DestroyWindow(hwnd);
        return 0;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        wchar_t text[96];
        OSVERSIONINFOW v = { sizeof v };
        HDC dc = BeginPaint(hwnd, &ps);

        GetVersionExW(&v);
        swprintf(text, 96, L"Built with Visual C++ %d for Windows %lu.%lu on ARM", _MSC_VER, v.dwMajorVersion, v.dwMinorVersion);
        SetBkMode(dc, TRANSPARENT);
        TextOutW(dc, 20, 20, text, lstrlenW(text));
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    WNDCLASSW wc = { 0 };
    MSG msg;
    HWND hwnd;

    wc.lpfnWndProc = WndProc;
    wc.hInstance = inst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = L"XpSdkTest";
    if (!RegisterClassW(&wc)) return 1;
    hwnd = CreateWindowW(L"XpSdkTest", L"SDK test", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 460, 150, NULL, NULL, inst, NULL);
    if (hwnd == NULL) return 2;
    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return 0;
}

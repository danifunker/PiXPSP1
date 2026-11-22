//
// stackdlg.cpp: CStackDlg, the dialog that shows the call stack of a fail fast (shared\util\
// stackdlg.cpp of the COM+ tree, which no tree has). Written after the x86 XP SP1 binaries (the copy
// in colbact.dll) and the symbols and types of the published util.lib. The dialog (601) is loaded
// from comsvcs.dll, which has none in XP SP1: DialogBoxParam fails there and the fail fast goes on
// to end the process, as it does on XP.
//

#include <windows.h>
#include "stackdlg.h"

#define IDD_STACKDLG    601

BOOL __stdcall CStackDlg::CenterWindow(HWND hWnd)
{
    RECT rcDlg;
    RECT rcArea;
    RECT rcCenter;
    HWND hWndCenter = GetDesktopWindow();

    GetWindowRect(hWnd, &rcDlg);
    GetClientRect(hWndCenter, &rcArea);
    GetClientRect(hWndCenter, &rcCenter);
    MapWindowPoints(hWndCenter, hWndCenter, (POINT *)&rcCenter, 2);

    int DlgWidth = rcDlg.right - rcDlg.left;
    int DlgHeight = rcDlg.bottom - rcDlg.top;
    int xLeft = (rcCenter.left + rcCenter.right) / 2 - DlgWidth / 2;
    int yTop = (rcCenter.top + rcCenter.bottom) / 2 - DlgHeight / 2;

    if (xLeft < rcArea.left) {
        xLeft = rcArea.left;
    } else if (xLeft + DlgWidth > rcArea.right) {
        xLeft = rcArea.right - DlgWidth;
    }

    if (yTop < rcArea.top) {
        yTop = rcArea.top;
    } else if (yTop + DlgHeight > rcArea.bottom) {
        yTop = rcArea.bottom - DlgHeight;
    }

    return SetWindowPos(hWnd, NULL, xLeft, yTop, -1, -1, SWP_NOSIZE);
}

BOOL CStackDlg::SwitchToInteractiveDesktop()
{
    m_hwinstaCurrent = GetProcessWindowStation();
    if (m_hwinstaCurrent == NULL) {
        return FALSE;
    }

    m_hdeskCurrent = GetThreadDesktop(GetCurrentThreadId());
    if (m_hdeskCurrent == NULL) {
        return FALSE;
    }

    m_hwinsta = OpenWindowStationW(L"winsta0", FALSE, 0x37f);
    if (m_hwinsta == NULL || !SetProcessWindowStation(m_hwinsta)) {
        return FALSE;
    }

    m_hdeskTest = GetThreadDesktop(GetCurrentThreadId());
    if (m_hdeskTest == NULL) {
        return FALSE;
    }

    m_hDesk = OpenDesktopW(L"default", 0, FALSE, DESKTOP_CREATEWINDOW | DESKTOP_WRITEOBJECTS | DESKTOP_SWITCHDESKTOP);
    if (m_hDesk == NULL) {
        return FALSE;
    }

    return SetThreadDesktop(m_hDesk) ? TRUE : FALSE;
}

BOOL CStackDlg::ResetDesktop()
{
    if (!SetProcessWindowStation(m_hwinstaCurrent) || !SetThreadDesktop(m_hdeskCurrent) ||
        !CloseWindowStation(m_hwinsta)) {

        return FALSE;
    }

    return CloseDesktop(m_hDesk) ? TRUE : FALSE;
}

INT_PTR __stdcall CStackDlg::StackDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg) {
    case WM_INITDIALOG:
        SetDlgItemTextW(hDlg, IDD_STACKDLG, (LPCWSTR)lParam);
        CenterWindow(hDlg);
        break;

    case WM_COMMAND:
        if (HIWORD(wParam) == 0) {
            EndDialog(hDlg, LOWORD(wParam));
            return TRUE;
        }

        break;
    }

    return FALSE;
}

LRESULT CStackDlg::DoModal()
{
    if (!SwitchToInteractiveDesktop()) {
        return -1;
    }

    HMODULE hModule = LoadLibraryExW(L"comsvcs.dll", NULL, LOAD_LIBRARY_AS_DATAFILE);
    INT_PTR nRet = DialogBoxParamW(hModule, MAKEINTRESOURCEW(IDD_STACKDLG), NULL, StackDlgProc, (LPARAM)m_szMsg);
    FreeLibrary(hModule);
    ResetDesktop();
    return nRet;
}

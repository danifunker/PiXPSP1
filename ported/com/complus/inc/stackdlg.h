//
// stackdlg.h: CStackDlg, the dialog of comsvcs.dll (resource 601) that shows the call stack of a
// fail fast on the interactive desktop (shared\util\stackdlg.cpp of the COM+ tree, which no tree
// has; written after the x86 XP SP1 binaries and the symbols and types of the published util.lib).
//

#ifndef _STACKDLG_H_
#define _STACKDLG_H_

#include <windows.h>

class CStackDlg
{
public:
    CStackDlg(LPWSTR szMsg)     { m_szMsg = szMsg; }
    ~CStackDlg()                {}
    static BOOL __stdcall CenterWindow(HWND hWnd);
    static INT_PTR __stdcall StackDlgProc(HWND hDlg, UINT uMsg, WPARAM wParam, LPARAM lParam);
    LRESULT DoModal();

private:
    BOOL SwitchToInteractiveDesktop();
    BOOL ResetDesktop();

    HWND m_hWnd;
    LPWSTR m_szMsg;
    HDESK m_hdeskCurrent;
    HDESK m_hdeskTest;
    HDESK m_hDesk;
    HWINSTA m_hwinstaCurrent;
    HWINSTA m_hwinsta;
};

#endif

// arminl.cpp: inline member functions of the headers that the export list of the library names
// (mfc42u.def) and nothing in the library calls out of line. The compiler of Visual C++ 6.0 left
// a copy of each in the objects, so they were there to export; this one emits an inline function
// only where it is used. A program built with the DLL imports them when its own compiler does
// not expand them (classes of the DLL are dllimport there), so they are named here, each by its
// address, which leaves the copy the export list wants.

#include "stdafx.h"

class _AFX_ARM_INLINES : public CWnd
{
public:
	typedef void (CWnd::*PMOUSE)(UINT, CPoint);
	static const PMOUSE rgMouse[];
};

const _AFX_ARM_INLINES::PMOUSE _AFX_ARM_INLINES::rgMouse[] =
{
	&_AFX_ARM_INLINES::OnLButtonUp,
	&_AFX_ARM_INLINES::OnMButtonDblClk,
	&_AFX_ARM_INLINES::OnMButtonDown,
	&_AFX_ARM_INLINES::OnMButtonUp,
	&_AFX_ARM_INLINES::OnMouseMove,
	&_AFX_ARM_INLINES::OnRButtonDblClk,
	&_AFX_ARM_INLINES::OnRButtonDown,
	&_AFX_ARM_INLINES::OnRButtonUp,
};

extern BOOL (CWnd::* const _afxArmKillTimer)(UINT_PTR) = &CWnd::KillTimer;
extern void (CStringArray::* const _afxArmSetAt)(INT_PTR, LPCTSTR) = &CStringArray::SetAt;

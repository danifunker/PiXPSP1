//
// security.h: the caller checks of the tier 1 objects of COM+ Events (tier1\security.cpp of the
// original tree; es.dll of XP SP1 76b86bc6-76b86d0b): is the caller an administrator, the SID of the
// calling user.
//
// Reconstructed from the x86 es.dll of the SP1 CD; no tree has the source.
//

#ifndef _SECURITY_H_
#define _SECURITY_H_

// 76b86bc6: the token of the thread (or else of the process) has the Administrators group
BOOL IsCallerAdministrator(void);

// 76b86c30: the SID of the calling user as a string (on the COM task allocator), the user name on
// Windows 9x; NULL when the token cannot be opened
LPWSTR GetCurrentUserSid(void);

#endif // _SECURITY_H_

my %m = (
 '?ConstructElements@@YAXPAVCOleVariant@@H@Z' => '??$ConstructElements@VCOleVariant@@@@YAXPAVCOleVariant@@H@Z',
 '?ConstructElements@@YAXPAVCString@@H@Z' => '??$ConstructElements@VCString@@@@YAXPAVCString@@H@Z',
 '?CopyElements@@YAXPAVCOleVariant@@PBV1@H@Z' => '??$CopyElements@VCOleVariant@@@@YAXPAVCOleVariant@@PBV0@H@Z',
 '?CopyElements@@YAXPAVCString@@PBV1@H@Z' => '??$CopyElements@VCString@@@@YAXPAVCString@@PBV0@H@Z',
 '?DestructElements@@YAXPAVCOleVariant@@H@Z' => '??$DestructElements@VCOleVariant@@@@YAXPAVCOleVariant@@H@Z',
 '?DestructElements@@YAXPAVCString@@H@Z' => '??$DestructElements@VCString@@@@YAXPAVCString@@H@Z',
 '?SerializeElements@@YAXAAVCArchive@@PAVCOleVariant@@H@Z' => '??$SerializeElements@VCOleVariant@@@@YAXAAVCArchive@@PAVCOleVariant@@H@Z',
 '?SerializeElements@@YAXAAVCArchive@@PAVCString@@H@Z' => '??$SerializeElements@VCString@@@@YAXAAVCArchive@@PAVCString@@H@Z',
 '?FireEventV@COleControl@@IAAXJPAEUva_list@@@Z' => '?FireEventV@COleControl@@IAAXJPAEPAD@Z',
 '?FormatV@CString@@QAAXPBGUva_list@@@Z' => '?FormatV@CString@@QAAXPBGPAD@Z',
 '?InvokeHelperV@COleControlSite@@UAAXJGGPAXPBEUva_list@@@Z' => '?InvokeHelperV@COleControlSite@@UAAXJGGPAXPBEPAD@Z',
 '?InvokeHelperV@COleDispatchDriver@@QAAXJGGPAXPBEUva_list@@@Z' => '?InvokeHelperV@COleDispatchDriver@@QAAXJGGPAXPBEPAD@Z',
 '?SetPropertyV@COleControlSite@@UAAXJGUva_list@@@Z' => '?SetPropertyV@COleControlSite@@UAAXJGPAD@Z',
 '?PushStackArgs@CCmdTarget@@IAAJPAEPBEPAXGPAUtagDISPPARAMS@@PAIPAUtagVARIANT@@@Z' => '?PushStackArgs@CCmdTarget@@IAAJPAEPBEPAXGPAUtagDISPPARAMS@@PAIPAUtagVARIANT@@I@Z',
 '?FreeData@CString@@KIXPAUCStringData@@@Z' => '?FreeData@CString@@KAXPAUCStringData@@@Z',
 '?GetCookie@CInternetSession@@SAHPBDPBGAAVCString@@@Z' => '?GetCookie@CInternetSession@@SAHPBG0AAVCString@@@Z',
 '?GetCookie@CInternetSession@@SAHPBDPBGPAGK@Z' => '?GetCookie@CInternetSession@@SAHPBG0PAGK@Z',
 '?GetCookieLength@CInternetSession@@SAKPBDPBG@Z' => '?GetCookieLength@CInternetSession@@SAKPBG0@Z',
 '?SetCookie@CInternetSession@@SAHPBDPBG1@Z' => '?SetCookie@CInternetSession@@SAHPBG00@Z',
 '??0COleVariant@@QAA@PBU_ITEMIDLIST@@@Z' => '??0COleVariant@@QAA@PFBU_ITEMIDLIST@@@Z',
 '?Navigate2@CHtmlView@@QAAXPAU_ITEMIDLIST@@KPBG@Z' => '?Navigate2@CHtmlView@@QAAXPFAU_ITEMIDLIST@@KPBG@Z',
 '?KillTimer@CWnd@@QAAHH@Z' => '?KillTimer@CWnd@@QAAHI@Z',
 '?HashKey@@YAIK@Z' => '??$HashKey@K@@YAIK@Z',
);
my %same = map { $_ => 1 } qw(?OnLButtonUp@CWnd@@IAAXIVCPoint@@@Z ?OnMButtonDblClk@CWnd@@IAAXIVCPoint@@@Z ?OnMButtonDown@CWnd@@IAAXIVCPoint@@@Z ?OnMButtonUp@CWnd@@IAAXIVCPoint@@@Z ?OnMouseMove@CWnd@@IAAXIVCPoint@@@Z ?OnRButtonDblClk@CWnd@@IAAXIVCPoint@@@Z ?OnRButtonDown@CWnd@@IAAXIVCPoint@@@Z ?OnRButtonUp@CWnd@@IAAXIVCPoint@@@Z ?SetAt@CStringArray@@QAAXHPBG@Z);
my $n = 0;
s{^;PIXP-MISSING (\S+)( @ \d+ NONAME)}{ if ($m{$1}) { $n++; " $m{$1}$2" } elsif ($same{$1}) { $n++; " $1$2" } else { ";PIXP-MISSING $1$2" } }mge;
s{^;PIXP-MISSING }{; (PiXP: not exported: an inline helper of the headers that the Alpha release of 1998 happened to\r\n; have a copy of)\r\n;}m;
s{^;PIXP-MISSING }{;}mg;
print STDERR "$n names put back\n";
1;

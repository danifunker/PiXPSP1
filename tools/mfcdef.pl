#!/usr/bin/perl
# mfcdef.pl: the names of an export list of the MFC library of Visual C++ 6.0 (its Alpha release:
# VC98\MFC\SRC\PLATFORM\MFC42.DEF, MFC42U.DEF), as the compiler of the port and the headers of the
# XP tree give them. Used once for each list, on the whole file ($_), by the port's edit of it:
#
#   scratch/port.sh enduser/mfc42/src/mfc42.def "do 'tools/mfcdef.pl' or die"
#
# What differs:
#   va_list        a structure on Alpha, a character pointer on ARM
#   the template helpers of the collections (ConstructElements<CString> ...): the compiler of
#                  1998 named an explicit specialization as a plain function
#   PushStackArgs  takes the size of the arguments where there is a shadow area (_SHADOW_DOUBLES)
#   FreeData       __fastcall is nothing on ARM
#   item id lists  unaligned pointers in the headers of the XP tree
#   KillTimer      takes a UINT_PTR in the headers of the XP tree
use strict; use warnings;
my $n = 0;
$n += s/^( \S*)Uva_list\@\@(\S* \@ \d+ NONAME)/$1PAD$2/mg;
$n += s/^ \?(Construct|Destruct)Elements\@\@YAXPAV(\w+)\@\@H\@Z( \@ \d+ NONAME)/ ??\$${1}Elements\@V$2\@\@\@\@YAXPAV$2\@\@H\@Z$3/mg;
$n += s/^ \?CopyElements\@\@YAXPAV(\w+)\@\@PBV1\@H\@Z( \@ \d+ NONAME)/ ??\$CopyElements\@V$1\@\@\@\@YAXPAV$1\@\@PBV0\@H\@Z$2/mg;
$n += s/^ \?SerializeElements\@\@YAXAAVCArchive\@\@PAV(\w+)\@\@H\@Z( \@ \d+ NONAME)/ ??\$SerializeElements\@V$1\@\@\@\@YAXAAVCArchive\@\@PAV$1\@\@H\@Z$2/mg;
$n += s/^ \?HashKey\@\@YAI(K|PBD|PBG|ABUtagVARIANT\@\@)\@Z( \@ \d+ NONAME)/ ??\$HashKey\@$1\@\@YAI$1\@Z$2/mg;
$n += s/^( \?PushStackArgs\@CCmdTarget\@\@IAAJPAEPBEPAXGPAUtagDISPPARAMS\@\@PAIPAUtagVARIANT\@\@)(\@Z \@ \d+ NONAME)/$1I$2/mg;
$n += s/^( \?FreeData\@CString\@\@K)I(XPAUCStringData\@\@\@Z \@ \d+ NONAME)/$1A$2/mg;
$n += s/^( \S*)PBU_ITEMIDLIST\@\@(\S* \@ \d+ NONAME)/$1PFBU_ITEMIDLIST\@\@$2/mg;
$n += s/^( \S*)PAU_ITEMIDLIST\@\@(\S* \@ \d+ NONAME)/$1PFAU_ITEMIDLIST\@\@$2/mg;
$n += s/^( \?KillTimer\@CWnd\@\@QAAH)H(\@Z \@ \d+ NONAME)/$1I$2/mg;
# (afxChNil: C++ linkage in the headers of the XP tree; done by hand in each list, the type being
# that of TCHAR: " ?afxChNil@@3GA @ 7424 NONAME DATA" and "?afxChNil@@3DA")
print STDERR "mfcdef: $n names changed\n";
1;

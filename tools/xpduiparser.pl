#!/usr/bin/perl
# xpduiparser.pl y|l < parse.y|scan.l: the grammar and the scanner of DirectUI's markup with what
# XP's own Bison and Flex skeletons gave them written in (build/make-xpduiparser.sh tells what).
use strict;
my $kind = shift; local $/; $_ = <STDIN>; s/[\r\032]//g;
if ($kind eq 'y') {
    my $add = <<'END';

static int DUILex()
{
    BOOL fRes = TRUE;
    int t = yylex(&fRes);
    if (!fRes) { Parser::g_hrParse = E_OUTOFMEMORY; return 0; }
    return t;
}
#define yylex() DUILex()
#define YYMALLOC HAlloc
#define YYFREE   HFree
END
    # (yylex through a wrapper that turns a failed scanner into the end of the input, the parse
    # marked out of memory; Bison's own stack from DirectUI's heap)
    s{(//\} // namespace DirectUI\n)}{$1$add} or die "parse.y: no prologue\n";
    # (the namespace the prologue opens stays open over the parser, as the tail of XP's skeleton left
    # it closed before the last section, which opens it again: here that section goes on in it)
    s/(\n%%\n.*\n%%\n)\s*namespace DirectUI\s*\{/$1/s or die "parse.y: no namespace\n";
} else {
    my $top = <<'END';
%top{
#include "stdafx.h"
#include "parser.h"

#include "duiparserobj.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <stdlib.h>
#include <io.h>
// (the braces of this block must pair for Flex: the namespace opened through a macro)
#define DUI_NAMESPACE_OPEN namespace DirectUI {
#define DUI_NAMESPACE_CLOSE }
DUI_NAMESPACE_OPEN
#include "parse.cpp.h"

#pragma warning (push,3)
#pragma warning (disable:4244)
#pragma warning (disable:4102)
#pragma warning (disable:4127 4505 4018 4267 4273)

#define YY_NEVER_INTERACTIVE 1
#define YY_NO_UNISTD_H 1
// (the scanner reads through YY_INPUT, never from a file or a terminal)
#define isatty(fd) 0
#define fileno(f) 0
#define YY_DECL int yylex(BOOL* pfRes)
#define yyrestart DUIFlexRestart
}
END
    my $mem = <<'END';
void* yyalloc(yy_size_t cb) { return CUSTOMALLOC(cb); }
void* yyrealloc(void* pv, yy_size_t cb) { return CUSTOMREALLOC(pv, cb); }
void yyfree(void* pv) { if (pv) CUSTOMFREE(pv); }

#undef yyrestart
BOOL yyrestart(FILE* yyin)
{
    DUIFlexRestart(yyin);
    return YY_CURRENT_BUFFER != NULL;
}

END
    $_ = $top . $_;
    s/^%option yylineno$/%option yylineno noyyalloc noyyrealloc noyyfree nounput noinput/m or die "scan.l: no options\n";
    # (each call starts as succeeded)
    s/\n%%\n/\n%%\n    *pfRes = TRUE;\n\n/ or die "scan.l: no rules\n";
    # (the last section is inside the namespace the head opened)
    s/(\n%%\n.*\n%%\n)\s*namespace DirectUI\s*\{/$1/s or die "scan.l: no namespace\n";
    s/(void yy_delete_current_buffer\(\))/$mem$1/ or die "scan.l: no yy_delete_current_buffer\n";
}
print;

/*
 * The "JScript Author" object, as far as MSHTML needs it.
 *
 * Added for PiXPSP1 (Windows XP on the Raspberry Pi); not part of Wine.
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 *
 * MSHTML evaluates the expression() of a style sheet again whenever something the expression reads has
 * changed. To learn what it reads, its recalc engine creates the object of the ProgID "<language> Author"
 * and has IActiveScriptAuthor::GetScriptTextAttributes mark, character by character, the identifiers of the
 * expression and the dots between them (GETATTRTYPE_DEPSCAN). Without the object no expression is ever set:
 * the header of MMC's Extended view, whose height is "expression(TaskpadName.clientHeight)", stayed as high
 * as its table made it. Only that method does something here; the rest of the interface is for editors.
 */

#include "jscript.h"

#include "wine/debug.h"

WINE_DEFAULT_DEBUG_CHANNEL(jscript);

#define AUTHOR_GETATTRTYPE_DEPSCAN        0x0001
#define AUTHOR_GETATTRFLAG_THIS           0x0100
#define AUTHOR_ATTR_KEYWORD               0x0001
#define AUTHOR_ATTR_COMMENT               0x0002
#define AUTHOR_ATTR_OPERATOR              0x0008
#define AUTHOR_ATTR_NUMBER                0x0010
#define AUTHOR_ATTR_STRING                0x0020
#define AUTHOR_ATTR_IDENTIFIER            0x0100
#define AUTHOR_ATTR_MEMBERLOOKUP          0x0200
#define AUTHOR_ATTR_THIS                  0x0400

/* IActiveScriptAuthor {9C109DA0-7006-11d1-B36C-00A0C911E8B2}, as activaut.idl of the Platform SDK has it:
   Wine's headers do not declare it */
static const GUID IID_IActiveScriptAuthor_ = {0x9c109da0, 0x7006, 0x11d1, {0xb3, 0x6c, 0x00, 0xa0, 0xc9, 0x11, 0xe8, 0xb2}};

typedef struct ScriptAuthor ScriptAuthor;
typedef struct {
    HRESULT (WINAPI *QueryInterface)(ScriptAuthor *, REFIID, void **);
    ULONG (WINAPI *AddRef)(ScriptAuthor *);
    ULONG (WINAPI *Release)(ScriptAuthor *);
    HRESULT (WINAPI *AddNamedItem)(ScriptAuthor *, LPCOLESTR, DWORD, IDispatch *);
    HRESULT (WINAPI *AddScriptlet)(ScriptAuthor *, LPCOLESTR, LPCOLESTR, LPCOLESTR, LPCOLESTR, LPCOLESTR, LPCOLESTR, DWORD, DWORD);
    HRESULT (WINAPI *ParseScriptText)(ScriptAuthor *, LPCOLESTR, LPCOLESTR, LPCOLESTR, DWORD, DWORD);
    HRESULT (WINAPI *GetScriptTextAttributes)(ScriptAuthor *, LPCOLESTR, ULONG, LPCOLESTR, DWORD, WORD *);
    HRESULT (WINAPI *GetScriptletTextAttributes)(ScriptAuthor *, LPCOLESTR, ULONG, LPCOLESTR, DWORD, WORD *);
    HRESULT (WINAPI *GetRoot)(ScriptAuthor *, void **);
    HRESULT (WINAPI *GetLanguageFlags)(ScriptAuthor *, DWORD *);
    HRESULT (WINAPI *GetEventHandler)(ScriptAuthor *, IDispatch *, LPCOLESTR, LPCOLESTR, LPCOLESTR, void **);
    HRESULT (WINAPI *RemoveNamedItem)(ScriptAuthor *, LPCOLESTR);
    HRESULT (WINAPI *AddTypeLib)(ScriptAuthor *, REFGUID, DWORD, DWORD, DWORD);
    HRESULT (WINAPI *RemoveTypeLib)(ScriptAuthor *, REFGUID, DWORD, DWORD);
    HRESULT (WINAPI *GetChars)(ScriptAuthor *, DWORD, BSTR *);
    HRESULT (WINAPI *GetInfoFromContext)(ScriptAuthor *, LPCOLESTR, ULONG, ULONG, DWORD, DWORD *, ULONG *, ULONG *, MEMBERID *, LONG *, IUnknown **);
    HRESULT (WINAPI *IsCommitChar)(ScriptAuthor *, OLECHAR, BOOL *);
} ScriptAuthorVtbl;

struct ScriptAuthor {
    const ScriptAuthorVtbl *lpVtbl;
    LONG ref;
};

static HRESULT WINAPI Author_QueryInterface(ScriptAuthor *This, REFIID riid, void **ppv)
{
    if(IsEqualGUID(riid, &IID_IUnknown) || IsEqualGUID(riid, &IID_IActiveScriptAuthor_)) {
        *ppv = This;
        InterlockedIncrement(&This->ref);
        return S_OK;
    }
    *ppv = NULL;
    return E_NOINTERFACE;
}

static ULONG WINAPI Author_AddRef(ScriptAuthor *This)
{
    return InterlockedIncrement(&This->ref);
}

static ULONG WINAPI Author_Release(ScriptAuthor *This)
{
    LONG ref = InterlockedDecrement(&This->ref);
    if(!ref)
        free(This);
    return ref;
}

static BOOL ident_start(WCHAR c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || c == '$' || c > 0x7f; }
static BOOL ident_char(WCHAR c) { return ident_start(c) || (c >= '0' && c <= '9'); }

static BOOL is_keyword(const WCHAR *p, ULONG len)
{
    static const WCHAR *const words[] = {
        L"break", L"case", L"catch", L"continue", L"default", L"delete", L"do", L"else", L"false", L"finally", L"for",
        L"function", L"if", L"in", L"instanceof", L"new", L"null", L"return", L"switch", L"throw", L"true", L"try",
        L"typeof", L"var", L"void", L"while", L"with"
    };
    unsigned i;

    for(i = 0; i < ARRAY_SIZE(words); i++) {
        if(wcslen(words[i]) == len && !memcmp(words[i], p, len * sizeof(WCHAR)))
            return TRUE;
    }
    return FALSE;
}

/* Each character of the code gets the attribute of the token it is in. For a scan of dependencies those are
   the identifiers, "this" where it is asked for, and the dot between two of them; everything else is 0. */
static HRESULT WINAPI Author_GetScriptTextAttributes(ScriptAuthor *This, LPCOLESTR code, ULONG cch, LPCOLESTR delimiter,
        DWORD flags, WORD *attr)
{
    BOOL depscan = (flags & 0xff) == AUTHOR_GETATTRTYPE_DEPSCAN;
    ULONG i = 0, j;
    BOOL after_ident = FALSE;      /* the last token was an identifier or "this" */

    TRACE("(%p)->(%s %lu %s %lx %p)\n", This, debugstr_wn(code, cch), cch, debugstr_w(delimiter), flags, attr);

    if(!code || !attr)
        return E_POINTER;

    memset(attr, 0, cch * sizeof(WORD));

    while(i < cch) {
        WCHAR c = code[i];

        if(c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            i++;
        }else if(c == '/' && i + 1 < cch && code[i + 1] == '/') {
            for(j = i; j < cch && code[j] != '\n'; j++)
                if(!depscan) attr[j] = AUTHOR_ATTR_COMMENT;
            i = j; after_ident = FALSE;
        }else if(c == '/' && i + 1 < cch && code[i + 1] == '*') {
            for(j = i + 2; j + 1 < cch && !(code[j] == '*' && code[j + 1] == '/'); j++);
            j = j + 2 < cch ? j + 2 : cch;
            if(!depscan) { ULONG k; for(k = i; k < j; k++) attr[k] = AUTHOR_ATTR_COMMENT; }
            i = j; after_ident = FALSE;
        }else if(c == '"' || c == '\'') {
            for(j = i + 1; j < cch && code[j] != c; j++)
                if(code[j] == '\\' && j + 1 < cch) j++;
            j = j < cch ? j + 1 : cch;
            if(!depscan) { ULONG k; for(k = i; k < j; k++) attr[k] = AUTHOR_ATTR_STRING; }
            i = j; after_ident = FALSE;
        }else if(c >= '0' && c <= '9') {
            for(j = i; j < cch && (ident_char(code[j]) || code[j] == '.'); j++)
                if(!depscan) attr[j] = AUTHOR_ATTR_NUMBER;
            i = j; after_ident = FALSE;
        }else if(ident_start(c)) {
            WORD a;
            ULONG k;

            for(j = i; j < cch && ident_char(code[j]); j++);
            if(j - i == 4 && !memcmp(code + i, L"this", 4 * sizeof(WCHAR)))
                a = (flags & AUTHOR_GETATTRFLAG_THIS) ? AUTHOR_ATTR_THIS : (depscan ? 0 : AUTHOR_ATTR_KEYWORD);
            else if(is_keyword(code + i, j - i))
                a = depscan ? 0 : AUTHOR_ATTR_KEYWORD;
            else
                a = AUTHOR_ATTR_IDENTIFIER;
            for(k = i; k < j; k++) attr[k] = a;
            after_ident = a == AUTHOR_ATTR_IDENTIFIER || a == AUTHOR_ATTR_THIS;
            i = j;
        }else if(c == '.' && after_ident && i + 1 < cch && ident_start(code[i + 1])) {
            attr[i++] = AUTHOR_ATTR_MEMBERLOOKUP;
        }else {
            if(!depscan) attr[i] = AUTHOR_ATTR_OPERATOR;
            i++; after_ident = FALSE;
        }
    }

    return S_OK;
}

static HRESULT WINAPI Author_AddNamedItem(ScriptAuthor *This, LPCOLESTR name, DWORD flags, IDispatch *disp) { return S_OK; }
static HRESULT WINAPI Author_AddScriptlet(ScriptAuthor *This, LPCOLESTR a, LPCOLESTR b, LPCOLESTR c, LPCOLESTR d, LPCOLESTR e, LPCOLESTR f, DWORD g, DWORD h) { return E_NOTIMPL; }
static HRESULT WINAPI Author_ParseScriptText(ScriptAuthor *This, LPCOLESTR a, LPCOLESTR b, LPCOLESTR c, DWORD d, DWORD e) { return E_NOTIMPL; }
static HRESULT WINAPI Author_GetRoot(ScriptAuthor *This, void **node) { return E_NOTIMPL; }
static HRESULT WINAPI Author_GetLanguageFlags(ScriptAuthor *This, DWORD *flags) { if(!flags) return E_POINTER; *flags = 0; return S_OK; }
static HRESULT WINAPI Author_GetEventHandler(ScriptAuthor *This, IDispatch *a, LPCOLESTR b, LPCOLESTR c, LPCOLESTR d, void **e) { return E_NOTIMPL; }
static HRESULT WINAPI Author_RemoveNamedItem(ScriptAuthor *This, LPCOLESTR name) { return S_OK; }
static HRESULT WINAPI Author_AddTypeLib(ScriptAuthor *This, REFGUID a, DWORD b, DWORD c, DWORD d) { return E_NOTIMPL; }
static HRESULT WINAPI Author_RemoveTypeLib(ScriptAuthor *This, REFGUID a, DWORD b, DWORD c) { return E_NOTIMPL; }
static HRESULT WINAPI Author_GetChars(ScriptAuthor *This, DWORD a, BSTR *b) { return E_NOTIMPL; }
static HRESULT WINAPI Author_GetInfoFromContext(ScriptAuthor *This, LPCOLESTR a, ULONG b, ULONG c, DWORD d, DWORD *e, ULONG *f, ULONG *g, MEMBERID *h, LONG *i, IUnknown **j) { return E_NOTIMPL; }
static HRESULT WINAPI Author_IsCommitChar(ScriptAuthor *This, OLECHAR a, BOOL *b) { return E_NOTIMPL; }

static const ScriptAuthorVtbl AuthorVtbl = {
    Author_QueryInterface,
    Author_AddRef,
    Author_Release,
    Author_AddNamedItem,
    Author_AddScriptlet,
    Author_ParseScriptText,
    Author_GetScriptTextAttributes,
    Author_GetScriptTextAttributes,
    Author_GetRoot,
    Author_GetLanguageFlags,
    Author_GetEventHandler,
    Author_RemoveNamedItem,
    Author_AddTypeLib,
    Author_RemoveTypeLib,
    Author_GetChars,
    Author_GetInfoFromContext,
    Author_IsCommitChar
};

HRESULT create_jscript_author(IUnknown *outer, REFIID riid, void **ppv)
{
    ScriptAuthor *ret;
    HRESULT hres;

    if(outer) {
        *ppv = NULL;
        return CLASS_E_NOAGGREGATION;
    }

    ret = calloc(1, sizeof(*ret));
    if(!ret)
        return E_OUTOFMEMORY;
    ret->lpVtbl = &AuthorVtbl;
    ret->ref = 1;

    hres = Author_QueryInterface(ret, riid, ppv);
    Author_Release(ret);
    return hres;
}

/* The ProgIDs of the object, for every name of the language: MSHTML asks for "javascript Author" */
HRESULT register_jscript_author(void)
{
    static const WCHAR *const names[] = { L"JScript", L"JavaScript", L"JavaScript1.1", L"JavaScript1.2", L"JavaScript1.3",
                                          L"LiveScript", L"ECMAScript" };
    static const WCHAR clsid[] = L"{f414c261-6ac0-11cf-b6d1-00aa00bbbb58}";
    unsigned i;

    for(i = 0; i < ARRAY_SIZE(names); i++) {
        WCHAR key[64];
        HKEY hkey;

        swprintf(key, ARRAY_SIZE(key), L"%s Author\\CLSID", names[i]);
        if(RegCreateKeyExW(HKEY_CLASSES_ROOT, key, 0, NULL, 0, KEY_SET_VALUE, NULL, &hkey, NULL))
            return HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
        RegSetValueExW(hkey, NULL, 0, REG_SZ, (const BYTE *)clsid, sizeof(clsid));
        RegCloseKey(hkey);
    }
    return S_OK;
}

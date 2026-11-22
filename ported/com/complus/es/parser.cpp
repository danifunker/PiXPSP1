//
// parser.cpp: the query engine of COM+ Events (queryengine\parser.cpp of the original tree): the
// lexer and the recursive-descent parser of the criteria language (see parser.h), the expression
// it builds (comparisons combined into a disjunction of conjunctions), the plan the expression is
// compiled to, and the parsed query that runs the plan over the rows of a source.
//
// Reconstructed from es.dll of XP SP1 (76b8981b-76b8b301; no tree has the source). The classes are
// es.dll's (their vtables 76b7804c-76b78144); their names are ours.
//

#include "es.h"
#include "parser.h"

// {40dc2ae8-7f2c-11d2-a3f3-3078302c2030} ... the ids of the query engine's interfaces (76b7cb40,
// 76b7cb50, 76b7cb60; the third is not compared anywhere in the image)
const IID IID_IQuery =
    { 0x40dc2ae8, 0x7f2c, 0x11d2, { 0xa3, 0xf3, 0x30, 0x78, 0x30, 0x2c, 0x20, 0x30 } };
const IID IID_IQueryParser =
    { 0x40dc2ae9, 0x7f2c, 0x11d2, { 0xa3, 0xf3, 0x30, 0x78, 0x30, 0x2c, 0x20, 0x30 } };
const IID IID_IQueryRowSource =
    { 0x40dc2aea, 0x7f2c, 0x11d2, { 0xa3, 0xf3, 0x30, 0x78, 0x30, 0x2c, 0x20, 0x30 } };

// A source's Evaluate may fail with this one for a row it cannot read (tier 3's
// REGDB_E_ROWINCOMPLETE, table.h): the plan takes it as the row not matching.
#define QE_E_ROWINCOMPLETE      ((HRESULT)0x8004F001L)

// ---- the tokens ---------------------------------------------------------------------------------
enum
{
    TOK_ERROR       = 0x00,
    TOK_ALL         = 0x01,
    TOK_AND         = 0x02,     // AND, &
    TOK_OR          = 0x03,     // OR, |
    TOK_NOT         = 0x04,     // NOT, !, ~
    TOK_TRUE        = 0x05,
    TOK_FALSE       = 0x06,
    TOK_NULL        = 0x07,
    TOK_STRING      = 0x08,     // '...', "..."
    TOK_GUID        = 0x09,     // {...}
    TOK_NUMBER      = 0x0a,
    TOK_IDENTIFIER  = 0x0b,     // a field name (letters and digits, one '.' allowed)
    TOK_EQ          = 0x0c,     // =, ==
    TOK_NE          = 0x0d,     // !=, ~=, <>
    TOK_LT          = 0x0e,
    TOK_LE          = 0x0f,
    TOK_GT          = 0x10,
    TOK_GE          = 0x11,
    TOK_LPAREN      = 0x12,
    TOK_RPAREN      = 0x13,
    TOK_END         = 0x14
};

// the keywords, in their order for the binary search (76b9fd48)
static struct
{
    LPCWSTR psz;
    int cch;
    int token;
} s_keywords[] =
{
    { L"ALL",   3, TOK_ALL },
    { L"AND",   3, TOK_AND },
    { L"FALSE", 5, TOK_FALSE },
    { L"NOT",   3, TOK_NOT },
    { L"NULL",  4, TOK_NULL },
    { L"OR",    2, TOK_OR },
    { L"TRUE",  4, TOK_TRUE },
};

// ---- the lexer ----------------------------------------------------------------------------------
class CLexer
{
public:
    CLexer(LPCWSTR psz);                                                             // 76b8993f
    ~CLexer() { FreeValue(); }                                                       // 76b8a2b5

    // the next token (m_token, its value in m_value), TOK_ERROR when the text is not one
    int NextToken();                                                                 // 76b89dfd

protected:
    void FreeValue();                                                                // 76b89958
    int LookupKeyword();                                                             // 76b8997c
    int ScanString(WCHAR wchQuote);                                                  // 76b89a08
    int ParseDigits(LPCWSTR* ppsz, LONGLONG* pll);                                   // 76b89aea
    int ScanNumber();                                                                // 76b89b69
    int ScanIdentifier();                                                            // 76b89c12
    int ScanGuid();                                                                  // 76b89cd9

    LPCWSTR m_pszPos;                       // +00 the next character
    LPCWSTR m_pszToken;                     // +04 the start of the current token
    LPCWSTR m_pszStart;                     // +08 the criteria
    int m_token;                            // +0c
    int m_kind;                             // +10 the token whose value m_value holds
    union
    {
        struct
        {
            ULONG cch;
            LPWSTR psz;                     // CoTaskMemAlloc'ed
        } str;                              // TOK_STRING, TOK_GUID, TOK_IDENTIFIER
        LONGLONG ll;                        // TOK_NUMBER
    } m_value;                              // +18
};

// 76b8993f
CLexer::CLexer(LPCWSTR psz)
{
    m_pszPos = psz;
    m_pszToken = psz;
    m_pszStart = psz;
    m_token = TOK_ERROR;
    m_kind = TOK_ERROR;
}

// 76b89958
void CLexer::FreeValue()
{
    if (m_kind == TOK_STRING || m_kind == TOK_GUID || m_kind == TOK_IDENTIFIER)
        CoTaskMemFree(m_value.str.psz);
    m_kind = TOK_ERROR;
}

// 76b8997c: a keyword at m_pszPos (not followed by a letter)
int CLexer::LookupKeyword()
{
    int lo = 0;
    int hi = 6;

    do
    {
        int mid = (lo + hi) / 2;
        int cch = s_keywords[mid].cch;
        int r = _wcsnicmp(m_pszPos, s_keywords[mid].psz, cch);
        if (r < 0)
        {
            hi = mid - 1;
        }
        else if (r > 0)
        {
            lo = mid + 1;
        }
        else
        {
            if (iswctype(m_pszPos[cch], _ALPHA))
                return TOK_ERROR;
            FreeValue();
            m_pszPos += cch;
            m_token = s_keywords[mid].token;
            return m_token;
        }
    } while (lo <= hi);

    return TOK_ERROR;
}

// 76b89a08: a string in quotes; \' and \" stand for the quote characters
int CLexer::ScanString(WCHAR wchQuote)
{
    LPCWSTR p = m_pszPos;
    ULONG cch = 0;
    WCHAR wch;

    for (;;)
    {
        p++;
next:
        wch = *p;
        if (wch == 0)
            break;
        if (wch == L'\\' && (p[1] == L'\'' || p[1] == L'"'))
        {
            cch++;
            p += 2;
            goto next;
        }
        if (wch == wchQuote)
            break;
        cch++;
    }
    if (wch != wchQuote)
        return TOK_ERROR;

    FreeValue();
    m_token = TOK_STRING;
    m_kind = TOK_STRING;
    m_value.str.cch = cch;
    m_value.str.psz = (LPWSTR)CoTaskMemAlloc((cch + 1) * sizeof(WCHAR));
    ES_CHECK_ALLOC(m_value.str.psz, ES_CAT_TIER1);

    LPCWSTR s = m_pszPos + 1;
    m_pszPos = p + 1;
    for (ULONG i = 0; i < cch; i++)
    {
        if (*s == L'\\' && (s[1] == L'\'' || s[1] == L'"'))
        {
            m_value.str.psz[i] = s[1];
            s += 2;
        }
        else
        {
            m_value.str.psz[i] = *s;
            s++;
        }
    }
    m_value.str.psz[cch] = 0;
    return TOK_STRING;
}

// 76b89aea: decimal digits; TOK_ERROR when the number does not fit in 64 bits
int CLexer::ParseDigits(LPCWSTR* ppsz, LONGLONG* pll)
{
    *pll = 0;
    while (iswctype(**ppsz, _DIGIT))
    {
        LONGLONG ll = *pll * 10 + (int)**ppsz - L'0';
        if (ll / 10 != *pll)
            return TOK_ERROR;
        *pll = ll;
        (*ppsz)++;
    }
    return TOK_NUMBER;
}

// 76b89b69: a number with an optional sign
int CLexer::ScanNumber()
{
    BOOLEAN fNegative = FALSE;
    LPCWSTR p = m_pszPos;

    if (*p == L'-')
    {
        fNegative = TRUE;
        p++;
    }
    else if (*p == L'+')
    {
        p++;
    }

    LONGLONG ll = 0;
    int token = ParseDigits(&p, &ll);
    if (token == TOK_NUMBER)
    {
        if (fNegative ? (ULONGLONG)ll > 0x8000000000000000ui64
                      : (ULONGLONG)ll > 0x7fffffffffffffffui64)
            return TOK_ERROR;
        m_pszPos = p;
        FreeValue();
        m_token = TOK_NUMBER;
        m_kind = TOK_NUMBER;
        if (fNegative)
            ll = -ll;
        m_value.ll = ll;
    }
    return token;
}

// 76b89c12: a field name: letters and digits, and once a '.' followed by a letter
int CLexer::ScanIdentifier()
{
    LPCWSTR p = m_pszPos;

    while (iswctype(*p, _ALPHA | _DIGIT))
        p++;
    if (*p == L'.')
    {
        p++;
        if (!iswctype(*p, _ALPHA))
            return TOK_ERROR;
        do
            p++;
        while (iswctype(*p, _ALPHA | _DIGIT));
    }

    ULONG cch = (ULONG)(p - m_pszPos);
    FreeValue();
    m_value.str.cch = cch;
    m_token = TOK_IDENTIFIER;
    m_kind = TOK_IDENTIFIER;
    m_value.str.psz = (LPWSTR)CoTaskMemAlloc((cch + 1) * sizeof(WCHAR));
    ES_CHECK_ALLOC(m_value.str.psz, ES_CAT_TIER1);
    memcpy(m_value.str.psz, m_pszPos, cch * sizeof(WCHAR));
    m_value.str.psz[cch] = 0;
    m_pszPos = p;
    return TOK_IDENTIFIER;
}

// 76b89cd9: a {GUID}; its value is the GUID in the form StringFromCLSID gives
int CLexer::ScanGuid()
{
    LPCWSTR pStart = m_pszPos;
    LPCWSTR p = pStart + 1;
    WCHAR wch = *p;

    if (wch != L'}')
    {
        while (wch != 0)
        {
            p++;
            wch = *p;
            if (wch == L'}')
                break;
        }
        if (*p != L'}')
            return TOK_ERROR;
    }
    p++;
    LPCWSTR pEnd = p;

    ULONG cch = (ULONG)(p - pStart);
    if (cch > 39)
        return TOK_ERROR;

    WCHAR sz[40];
    memcpy(sz, pStart, cch * sizeof(WCHAR));
    sz[cch] = 0;

    GUID guid;
    if (FAILED(CLSIDFromString(sz, &guid)))
        return TOK_ERROR;

    LPOLESTR psz = NULL;
    StringFromCLSID(guid, &psz);
    ES_CHECK_ALLOC(psz, ES_CAT_TIER1);

    cch = lstrlenW(psz);
    FreeValue();
    m_value.str.cch = cch;
    m_token = TOK_GUID;
    m_kind = TOK_GUID;
    m_value.str.psz = (LPWSTR)CoTaskMemAlloc((cch + 1) * sizeof(WCHAR));
    ES_CHECK_ALLOC(m_value.str.psz, ES_CAT_TIER1);
    memcpy(m_value.str.psz, psz, cch * sizeof(WCHAR));
    m_value.str.psz[cch] = 0;
    CoTaskMemFree(psz);
    m_pszPos = pEnd;
    return TOK_GUID;
}

// 76b89dfd
int CLexer::NextToken()
{
    while (*m_pszPos == L' ' || *m_pszPos == L'\t' || *m_pszPos == L'\n')
        m_pszPos++;
    m_pszToken = m_pszPos;

    WCHAR wch = *m_pszPos;
    if (iswctype(wch, _ALPHA))
    {
        int token = LookupKeyword();
        if (token != TOK_ERROR)
            return token;
        return ScanIdentifier();
    }

    int token;
    int cch = 1;
    switch (wch)
    {
    case 0:
        FreeValue();
        m_token = TOK_END;
        return TOK_END;

    case L'!':
    case L'~':
        if (m_pszPos[1] == L'=')
        {
            token = TOK_NE;
            cch = 2;
        }
        else
        {
            token = TOK_NOT;
        }
        break;

    case L'"':
    case L'\'':
        return ScanString(wch);

    case L'&':
        token = TOK_AND;
        break;

    case L'(':
        token = TOK_LPAREN;
        break;

    case L')':
        token = TOK_RPAREN;
        break;

    case L'+':
    case L'-':
        if (!iswctype(m_pszPos[1], _DIGIT))
            return TOK_ERROR;
        return ScanNumber();

    case L'0': case L'1': case L'2': case L'3': case L'4':
    case L'5': case L'6': case L'7': case L'8': case L'9':
        return ScanNumber();

    case L'<':
        if (m_pszPos[1] == L'>')
        {
            token = TOK_NE;
            cch = 2;
        }
        else if (m_pszPos[1] == L'=')
        {
            token = TOK_LE;
            cch = 2;
        }
        else
        {
            token = TOK_LT;
        }
        break;

    case L'=':
        token = TOK_EQ;
        if (m_pszPos[1] == L'=')
            cch = 2;
        break;

    case L'>':
        if (m_pszPos[1] == L'=')
        {
            token = TOK_GE;
            cch = 2;
        }
        else
        {
            token = TOK_GT;
        }
        break;

    case L'{':
        return ScanGuid();

    case L'|':
        token = TOK_OR;
        break;

    default:
        return TOK_ERROR;
    }

    FreeValue();
    m_pszPos += cch;
    m_token = token;
    return token;
}

// ---- the expression -------------------------------------------------------------------------------
class CExpr;
class CColumnRef;
class CLiteral;
class CComparison;
class CAnd;
class COr;
class CPlanNode;

// An expression node. Combining two nodes is a double dispatch: Combine(right) calls
// right->CombineXxx(this) with Xxx the kind of this node. The defaults are those of the leaves (a
// field, a value): they combine into nothing and compile to nothing.
class CExpr
{
public:
    virtual CExpr* Combine(CExpr* pRight, int op, CPool* pPool)                      // 76b8ab26
        { return NULL; }
    virtual CExpr* CombineComparison(CComparison* pLeft, int op, CPool* pPool)       // 76b8ab26
        { return NULL; }
    virtual CExpr* CombineOr(COr* pLeft, int op, CPool* pPool)                       // 76b8ab26
        { return NULL; }
    virtual CExpr* CombineAnd(CAnd* pLeft, int op, CPool* pPool)                     // 76b8ab26
        { return NULL; }
    // a copy that can be combined without changing this one
    virtual CExpr* Clone(CPool* pPool)                                               // 76b8abea
        { return this; }
    // the whole plan: a MoveNext node whose true branch tests the row and comes back to it
    virtual CPlanNode* Compile(PARAM_INFO* pInfo, CPool* pPool)                      // 76b85058
        { return NULL; }
    // the plan of one row: to pTrue when the row matches, pFalse when it does not; fKeyed when
    // the key term was already checked by a seek
    virtual CPlanNode* CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                                   CPlanNode* pTrue, CPlanNode* pFalse)              // 76b8adc8
        { return NULL; }
    // the term of this node (a comparison, the key of a conjunction)
    virtual void AddTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm)         // 76b8aea3
        { }
    // whether this node's key value is pKey
    virtual BOOLEAN HasKey(CLiteral* pKey)                                           // 76b8ad0e
        { return FALSE; }
    // adds this node to a disjunction
    virtual void AddTo(COr* pOr, CPool* pPool)                                       // 76b8ada3
        { }
};

// A field (vtable 76b780a4)
class CColumnRef : public CExpr
{
public:
    CColumnRef(int iColumn, LPCWSTR pszName, ULONG cch, CPool* pPool);               // 76b8a675

    LPWSTR m_pszName;                       // +04
    int m_iColumn;                          // +08
};

// 76b8a675
CColumnRef::CColumnRef(int iColumn, LPCWSTR pszName, ULONG cch, CPool* pPool)
{
    ULONG cb = (cch + 1) * sizeof(WCHAR);
    m_pszName = (LPWSTR)pPool->Alloc(cb);
    m_iColumn = iColumn;
    memcpy(m_pszName, pszName, cb);
}

// A value (vtable 76b7807c)
enum
{
    LIT_STRING  = 0,
    LIT_GUID    = 1,
    LIT_NUMBER  = 2,
    LIT_BOOL    = 3,
    LIT_NULL    = 4
};

class CLiteral : public CExpr
{
public:
    CLiteral(BOOL fGuid, LPCWSTR psz, ULONG cch, CPool* pPool);                      // 76b8b00f
    CLiteral(LONGLONG ll)                                                            // 76b8a62c
        { m_type = LIT_NUMBER; m_ll = ll; }
    CLiteral(BOOLEAN f)                                                              // 76b8a64c
        { m_type = LIT_BOOL; m_f = f; }
    CLiteral()                                                                       // 76b8a665
        { m_type = LIT_NULL; }

    virtual BOOLEAN HasKey(CLiteral* pKey);                                          // 76b8ad13

    // the term "field op this value"
    void BuildTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm, int op,
                   int iColumn);                                                     // 76b8aea6

    int m_type;                             // +04 LIT_*
    union
    {
        struct
        {
            LPWSTR m_psz;                   // +08 LIT_STRING, LIT_GUID
            ULONG m_cch;                    // +0c
        };
        LONGLONG m_ll;                      // +08 LIT_NUMBER
        BOOLEAN m_f;                        // +08 LIT_BOOL
    };
};

// 76b8b00f
CLiteral::CLiteral(BOOL fGuid, LPCWSTR psz, ULONG cch, CPool* pPool)
{
    ULONG cb = (cch + 1) * sizeof(WCHAR);
    m_type = fGuid;
    m_psz = (LPWSTR)pPool->Alloc(cb);
    memcpy(m_psz, psz, cb);
    m_cch = cch;
}

// 76b8ad13: the same value (strings exactly, GUIDs without case)
BOOLEAN CLiteral::HasKey(CLiteral* pKey)
{
    if (m_type != pKey->m_type)
        return FALSE;

    switch (m_type)
    {
    case LIT_STRING:
        if (m_cch != pKey->m_cch)
            return FALSE;
        return wcscmp(m_psz, pKey->m_psz) == 0;
    case LIT_GUID:
        return _wcsicmp(m_psz, pKey->m_psz) == 0;
    case LIT_NUMBER:
        return m_ll == pKey->m_ll;
    case LIT_BOOL:
        return m_f == pKey->m_f;
    case LIT_NULL:
        return TRUE;
    }
    return FALSE;
}

// 76b8aea6
void CLiteral::BuildTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm, int op,
                         int iColumn)
{
    pTerm->iColumn = iColumn;
    pTerm->op = op;
    memset(&pTerm->value, 0, sizeof(pTerm->value));

    switch (m_type)
    {
    case LIT_STRING:
        pTerm->value.vt = VT_LPWSTR;
        pTerm->value.pwszVal = (LPWSTR)pPool->Alloc((m_cch + 1) * sizeof(WCHAR));
        memcpy(pTerm->value.pwszVal, m_psz, (m_cch + 1) * sizeof(WCHAR));
        break;
    case LIT_GUID:
        pTerm->value.vt = VT_CLSID;
        pTerm->value.puuid = (CLSID*)pPool->Alloc(sizeof(CLSID));
        CLSIDFromString(m_psz, pTerm->value.puuid);
        break;
    case LIT_NUMBER:
        pTerm->value.vt = VT_I8;
        pTerm->value.hVal.QuadPart = m_ll;
        break;
    case LIT_BOOL:
        pTerm->value.vt = VT_BOOL;
        pTerm->value.boolVal = m_f ? VARIANT_TRUE : VARIANT_FALSE;
        break;
    case LIT_NULL:
        pTerm->value.vt = VT_EMPTY;
        break;
    }
}

// A comparison "field op value" (vtable 76b780cc)
class CComparison : public CExpr
{
public:
    CComparison(CColumnRef* pColumn, CLiteral* pValue, int op)                       // 76b8a6ba
        : m_pColumn(pColumn), m_pValue(pValue), m_op(op) { }

    virtual CExpr* Combine(CExpr* pRight, int op, CPool* pPool);                     // 76b8ab2b
    virtual CExpr* CombineComparison(CComparison* pLeft, int op, CPool* pPool);      // 76b8a934
    virtual CExpr* CombineOr(COr* pLeft, int op, CPool* pPool);                      // 76b8ab2b
    virtual CExpr* CombineAnd(CAnd* pLeft, int op, CPool* pPool);                    // 76b8ab2b
    virtual CPlanNode* Compile(PARAM_INFO* pInfo, CPool* pPool);                     // 76b8b05a
    virtual CPlanNode* CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                                   CPlanNode* pTrue, CPlanNode* pFalse);             // 76b8b106
    virtual void AddTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm);        // 76b8b18b
    virtual BOOLEAN HasKey(CLiteral* pKey);                                          // 76b8ad8a
    virtual void AddTo(COr* pOr, CPool* pPool);                                      // 76b8ada6

    CColumnRef* m_pColumn;                  // +04
    CLiteral* m_pValue;                     // +08
    int m_op;                               // +0c QOP_*
};

// The entries of a conjunction, by field index (8 bytes)
struct AND_ENTRY
{
    AND_ENTRY(CComparison* p, AND_ENTRY* pN = NULL) : pNode(p), pNext(pN) { }
    CComparison* pNode;
    AND_ENTRY* pNext;
};

// A conjunction of comparisons (vtable 76b7811c); m_pKey is the value of its "key field (field 0)
// = value" comparison
class CAnd : public CExpr
{
public:
    CAnd(CComparison* pA, CComparison* pB, CPool* pPool);                            // 76b8a807
    CAnd(AND_ENTRY* pHead, ULONG cTerms)                                             // 76b8a894
        : m_pHead(pHead), m_cTerms(cTerms), m_pKey(NULL) { }

    virtual CExpr* Combine(CExpr* pRight, int op, CPool* pPool);                     // 76b8a906
    virtual CExpr* CombineComparison(CComparison* pLeft, int op, CPool* pPool);      // 76b8a994
    virtual CExpr* CombineOr(COr* pLeft, int op, CPool* pPool);                      // 76b8a906
    virtual CExpr* CombineAnd(CAnd* pLeft, int op, CPool* pPool);                    // 76b8aa38
    virtual CExpr* Clone(CPool* pPool);                                              // 76b8ac8f
    virtual CPlanNode* Compile(PARAM_INFO* pInfo, CPool* pPool);                     // 76b8b05a
    virtual CPlanNode* CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                                   CPlanNode* pTrue, CPlanNode* pFalse);             // 76b8adcd
    virtual void AddTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm);        // 76b8b1ab
    virtual BOOLEAN HasKey(CLiteral* pKey);                                          // 76b8ad92
    virtual void AddTo(COr* pOr, CPool* pPool);                                      // 76b8adb7

    void Insert(AND_ENTRY* pEntry);                                                  // 76b8a8b1

    AND_ENTRY* m_pHead;                     // +04
    ULONG m_cTerms;                         // +08
    CLiteral* m_pKey;                       // +0c
};

// The entries of a disjunction (12 bytes); cRank counts the entries from this one on that share its
// key (what a keyed plan seeks once)
struct OR_ENTRY
{
    OR_ENTRY(CExpr* p) : pNode(p), cRank(1), pNext(NULL) { }
    CExpr* pNode;
    int cRank;
    OR_ENTRY* pNext;
};

// A disjunction of comparisons and conjunctions (vtable 76b780f4). m_fKeyed is never set by the
// binary (only cleared): the keyed plan (BuildKeyedPlan) is never used.
class COr : public CExpr
{
public:
    COr(CExpr* pNode, CPool* pPool);                                                 // 76b8a6da
    COr(OR_ENTRY* pHead) : m_pHead(pHead), m_fKeyed(FALSE) { }                       // (76b8abef)

    virtual CExpr* Combine(CExpr* pRight, int op, CPool* pPool);                     // 76b8a91d
    virtual CExpr* CombineComparison(CComparison* pLeft, int op, CPool* pPool);      // 76b8a9f9
    virtual CExpr* CombineOr(COr* pLeft, int op, CPool* pPool);                      // 76b8ab42
    virtual CExpr* CombineAnd(CAnd* pLeft, int op, CPool* pPool);                    // 76b8aa98
    virtual CExpr* Clone(CPool* pPool);                                              // 76b8abef
    virtual CPlanNode* Compile(PARAM_INFO* pInfo, CPool* pPool);                     // 76b8b0a2
    virtual CPlanNode* CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                                   CPlanNode* pTrue, CPlanNode* pFalse);             // 76b8ae3a

    void AddComparison(CComparison* pComparison, CPool* pPool);                      // 76b8a74a
    void AddAnd(CAnd* pAnd, CPool* pPool);                                           // 76b8a7b0

private:
    void InsertByKey(OR_ENTRY* pEntry, CLiteral* pKey);                              // 76b8a6ff
    void PushFront(OR_ENTRY* pEntry)
    {
        pEntry->pNext = m_pHead;
        pEntry->cRank = m_pHead != NULL ? m_pHead->cRank + 1 : 1;
        m_fKeyed = FALSE;
        m_pHead = pEntry;
    }
    // (this OR ...) AND pOther: each term ANDed with a copy of pOther (pOther itself for the last),
    // the results ORed (the AND branches of 76b8ab42 and 76b8aa98)
    CExpr* Distribute(CExpr* pOther, CPool* pPool)
    {
        OR_ENTRY* p = m_pHead;
        CExpr* pResult = p->pNode->Combine(pOther->Clone(pPool), QOP_AND, pPool);
        for (p = p->pNext; p->pNext != NULL; p = p->pNext)
            pResult = pResult->Combine(p->pNode->Combine(pOther->Clone(pPool), QOP_AND, pPool),
                                       QOP_OR, pPool);
        return pResult->Combine(p->pNode->Combine(pOther, QOP_AND, pPool), QOP_OR, pPool);
    }

public:
    OR_ENTRY* m_pHead;                      // +04
    BOOLEAN m_fKeyed;                       // +08
};

// ---- the plan -----------------------------------------------------------------------------------
// A node of the plan: Evaluate does its step on the source and gives the next node (NULL ends).
class CPlanNode
{
public:
    CPlanNode(CPlanNode* pTrue, CPlanNode* pFalse) : m_pTrue(pTrue), m_pFalse(pFalse) { }

    virtual CPlanNode* Evaluate(IQueryRowSource* pSource) = 0;
    virtual void SetTrue(CPlanNode* p)                                               // 76b8b2ea
        { m_pTrue = p; }
    virtual void SetFalse(CPlanNode* p)                                              // 76b8b2e0
        { m_pFalse = p; }

    CPlanNode* m_pTrue;                     // +04
    CPlanNode* m_pFalse;                    // +08
};

// to the next row (vtable 76b7804c)
class CNextRowNode : public CPlanNode
{
public:
    CNextRowNode() : CPlanNode(NULL, NULL) { }
    virtual CPlanNode* Evaluate(IQueryRowSource* pSource);                           // 76b8b254
};

// 76b8b254
CPlanNode* CNextRowNode::Evaluate(IQueryRowSource* pSource)
{
    return pSource->MoveNext() == S_OK ? m_pTrue : m_pFalse;
}

// the row's key (vtable 76b78058)
class CSeekNode : public CPlanNode
{
public:
    CSeekNode(CPlanNode* pTrue, CPlanNode* pFalse, QUERY_TERM* pKey)
        : CPlanNode(pTrue, pFalse), m_pKey(pKey) { }
    virtual CPlanNode* Evaluate(IQueryRowSource* pSource);                           // 76b8b271

    QUERY_TERM* m_pKey;                     // +0c
};

// 76b8b271
CPlanNode* CSeekNode::Evaluate(IQueryRowSource* pSource)
{
    return pSource->Seek(m_pKey->iColumn, &m_pKey->value) == S_OK ? m_pTrue : m_pFalse;
}

// the row matches (vtable 76b78064)
class CAcceptNode : public CPlanNode
{
public:
    CAcceptNode(CPlanNode* pNext) : CPlanNode(pNext, pNext) { }
    virtual CPlanNode* Evaluate(IQueryRowSource* pSource);                           // 76b8b299
    virtual void SetFalse(CPlanNode* p)                                              // 76b8b2f4
        { m_pTrue = p; m_pFalse = p; }
};

// 76b8b299
CPlanNode* CAcceptNode::Evaluate(IQueryRowSource* pSource)
{
    pSource->Accept();
    return m_pTrue;
}

// the row satisfies the terms (vtable 76b78070)
class CTestNode : public CPlanNode
{
public:
    CTestNode(ULONG cTerms, QUERY_TERM* pTerms, CPlanNode* pTrue, CPlanNode* pFalse) // 76b8a585
        : CPlanNode(pTrue, pFalse), m_cTerms(cTerms), m_pTerms(pTerms) { }
    virtual CPlanNode* Evaluate(IQueryRowSource* pSource);                           // 76b8b2ad

    ULONG m_cTerms;                         // +0c
    QUERY_TERM* m_pTerms;                   // +10
};

// 76b8b2ad
CPlanNode* CTestNode::Evaluate(IQueryRowSource* pSource)
{
    HRESULT hr = pSource->Evaluate(m_cTerms, m_pTerms);
    if (hr == S_OK)
        return m_pTrue;
    if (hr == S_FALSE || hr == QE_E_ROWINCOMPLETE)
        return m_pFalse;
    return NULL;
}

// ---- the expression's methods -------------------------------------------------------------------

// 76b8ab2b
CExpr* CComparison::Combine(CExpr* pRight, int op, CPool* pPool)
{
    return pRight->CombineComparison(this, op, pPool);
}

// 76b8a934
CExpr* CComparison::CombineComparison(CComparison* pLeft, int op, CPool* pPool)
{
    if (op == QOP_OR)
    {
        COr* pOr = new (pPool) COr(pLeft, pPool);
        pOr->AddComparison(this, pPool);
        return pOr;
    }
    return new (pPool) CAnd(pLeft, this, pPool);
}

// 76b8ab2b (the same code as Combine)
CExpr* CComparison::CombineOr(COr* pLeft, int op, CPool* pPool)
{
    return pLeft->CombineComparison(this, op, pPool);
}

// 76b8ab2b (the same code as Combine)
CExpr* CComparison::CombineAnd(CAnd* pLeft, int op, CPool* pPool)
{
    return pLeft->CombineComparison(this, op, pPool);
}

// 76b8b05a (the same code as CAnd::Compile)
CPlanNode* CComparison::Compile(PARAM_INFO* pInfo, CPool* pPool)
{
    CPlanNode* pNext = new (pPool) CNextRowNode();
    pNext->SetTrue(CompilePlan(pInfo, pPool, FALSE, pNext, pNext));
    return pNext;
}

// 76b8b106
CPlanNode* CComparison::CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                                    CPlanNode* pTrue, CPlanNode* pFalse)
{
    if (fKeyed)
        return new (pPool) CAcceptNode(pTrue);

    QUERY_TERM* pTerm = (QUERY_TERM*)pPool->Alloc(sizeof(QUERY_TERM));
    m_pValue->BuildTerm(pInfo, pPool, pTerm, m_op, m_pColumn->m_iColumn);
    return new (pPool) CTestNode(1, pTerm, pTrue, pFalse);
}

// 76b8b18b
void CComparison::AddTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm)
{
    m_pValue->BuildTerm(pInfo, pPool, pTerm, m_op, m_pColumn->m_iColumn);
}

// 76b8ad8a
BOOLEAN CComparison::HasKey(CLiteral* pKey)
{
    return m_pValue->HasKey(pKey);
}

// 76b8ada6
void CComparison::AddTo(COr* pOr, CPool* pPool)
{
    pOr->AddComparison(this, pPool);
}

// 76b8a807: the conjunction of two comparisons, the one of the lower field first
CAnd::CAnd(CComparison* pA, CComparison* pB, CPool* pPool)
{
    m_pHead = NULL;
    m_pKey = NULL;
    m_cTerms = 2;

    CComparison* pFirst;
    CComparison* pSecond;
    if (pA->m_pColumn->m_iColumn < pB->m_pColumn->m_iColumn)
    {
        pFirst = pA;
        pSecond = pB;
    }
    else
    {
        pFirst = pB;
        pSecond = pA;
    }
    AND_ENTRY* pEntry = new (pPool) AND_ENTRY(pSecond);
    m_pHead = new (pPool) AND_ENTRY(pFirst, pEntry);
    if (pFirst->m_op == QOP_EQ && pFirst->m_pColumn->m_iColumn == 0)
        m_pKey = pFirst->m_pValue;
}

// 76b8a906
CExpr* CAnd::Combine(CExpr* pRight, int op, CPool* pPool)
{
    return pRight->CombineAnd(this, op, pPool);
}

// 76b8a994
CExpr* CAnd::CombineComparison(CComparison* pLeft, int op, CPool* pPool)
{
    if (op == QOP_AND)
    {
        Insert(new (pPool) AND_ENTRY(pLeft));
        return this;
    }
    COr* pOr = new (pPool) COr(pLeft, pPool);
    pOr->AddAnd(this, pPool);
    return pOr;
}

// 76b8a906 (the same code as Combine)
CExpr* CAnd::CombineOr(COr* pLeft, int op, CPool* pPool)
{
    return pLeft->CombineAnd(this, op, pPool);
}

// 76b8aa38
CExpr* CAnd::CombineAnd(CAnd* pLeft, int op, CPool* pPool)
{
    if (op == QOP_AND)
    {
        AND_ENTRY* p = pLeft->m_pHead;
        while (p != NULL)
        {
            AND_ENTRY* pNext = p->pNext;
            Insert(p);
            p = pNext;
        }
        return this;
    }
    COr* pOr = new (pPool) COr(pLeft, pPool);
    pOr->AddAnd(this, pPool);
    return pOr;
}

// 76b8ac8f. Note: the copy has no key (the binary's: m_pKey is not copied).
CExpr* CAnd::Clone(CPool* pPool)
{
    AND_ENTRY* pFirst = new (pPool) AND_ENTRY(m_pHead->pNode);
    AND_ENTRY* pLast = pFirst;
    for (AND_ENTRY* p = m_pHead->pNext; p != NULL; p = p->pNext)
    {
        AND_ENTRY* pEntry = new (pPool) AND_ENTRY(p->pNode);
        pLast->pNext = pEntry;
        pLast = pEntry;
    }
    return new (pPool) CAnd(pFirst, m_cTerms);
}

// 76b8b05a (the same code as CComparison::Compile)
CPlanNode* CAnd::Compile(PARAM_INFO* pInfo, CPool* pPool)
{
    CPlanNode* pNext = new (pPool) CNextRowNode();
    pNext->SetTrue(CompilePlan(pInfo, pPool, FALSE, pNext, pNext));
    return pNext;
}

// 76b8adcd: one test of all the terms (without the key when it was sought)
CPlanNode* CAnd::CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                             CPlanNode* pTrue, CPlanNode* pFalse)
{
    AND_ENTRY* p = m_pHead;
    ULONG cTerms = m_cTerms;
    if (fKeyed)
    {
        p = p->pNext;
        cTerms--;
    }

    QUERY_TERM* pTerms = (QUERY_TERM*)pPool->Alloc(cTerms * sizeof(QUERY_TERM));
    QUERY_TERM* pTerm = pTerms;
    for (; p != NULL; p = p->pNext, pTerm++)
        p->pNode->AddTerm(pInfo, pPool, pTerm);
    return new (pPool) CTestNode(cTerms, pTerms, pTrue, pFalse);
}

// 76b8b1ab
void CAnd::AddTerm(PARAM_INFO* pInfo, CPool* pPool, QUERY_TERM* pTerm)
{
    m_pKey->BuildTerm(pInfo, pPool, pTerm, QOP_EQ, 0);
}

// 76b8ad92
BOOLEAN CAnd::HasKey(CLiteral* pKey)
{
    if (m_pKey == NULL)
        return FALSE;
    return m_pKey->HasKey(pKey);
}

// 76b8adb7
void CAnd::AddTo(COr* pOr, CPool* pPool)
{
    pOr->AddAnd(this, pPool);
}

// 76b8a8b1: by field index, after the entries of the same field
void CAnd::Insert(AND_ENTRY* pEntry)
{
    int iColumn = pEntry->pNode->m_pColumn->m_iColumn;
    AND_ENTRY* pPrev = NULL;
    AND_ENTRY* p = m_pHead;

    while (p != NULL && p->pNode->m_pColumn->m_iColumn <= iColumn)
    {
        pPrev = p;
        p = p->pNext;
    }
    pEntry->pNext = p;
    if (pPrev == NULL)
        m_pHead = pEntry;
    else
        pPrev->pNext = pEntry;

    if (pEntry->pNode->m_op == QOP_EQ && iColumn == 0)
        m_pKey = pEntry->pNode->m_pValue;
    m_cTerms++;
}

// 76b8a6da
COr::COr(CExpr* pNode, CPool* pPool)
{
    m_pHead = NULL;
    m_fKeyed = FALSE;
    pNode->AddTo(this, pPool);
}

// 76b8a91d
CExpr* COr::Combine(CExpr* pRight, int op, CPool* pPool)
{
    return pRight->CombineOr(this, op, pPool);
}

// 76b8a9f9
CExpr* COr::CombineComparison(CComparison* pLeft, int op, CPool* pPool)
{
    if (op == QOP_OR)
    {
        AddComparison(pLeft, pPool);
        return this;
    }
    for (OR_ENTRY* p = m_pHead; p != NULL; p = p->pNext)
        p->pNode = p->pNode->CombineComparison(pLeft, QOP_AND, pPool);
    return this;
}

// 76b8ab42
CExpr* COr::CombineOr(COr* pLeft, int op, CPool* pPool)
{
    if (op == QOP_OR)
    {
        COr* pTo;
        COr* pFrom;
        if (m_fKeyed)
        {
            pTo = this;
            pFrom = pLeft;
        }
        else
        {
            pTo = pLeft;
            pFrom = this;
        }
        for (OR_ENTRY* p = pFrom->m_pHead; p != NULL; p = p->pNext)
            p->pNode->AddTo(pTo, pPool);
        return pTo;
    }
    return Distribute(pLeft, pPool);
}

// 76b8aa98
CExpr* COr::CombineAnd(CAnd* pLeft, int op, CPool* pPool)
{
    if (op == QOP_OR)
    {
        AddAnd(pLeft, pPool);
        return this;
    }
    return Distribute(pLeft, pPool);
}

// 76b8abef. Note: the copies' ranks are all 1 (the binary's).
CExpr* COr::Clone(CPool* pPool)
{
    OR_ENTRY* pFirst = new (pPool) OR_ENTRY(m_pHead->pNode->Clone(pPool));
    OR_ENTRY* pLast = pFirst;
    for (OR_ENTRY* p = m_pHead->pNext; p != NULL; p = p->pNext)
    {
        OR_ENTRY* pEntry = new (pPool) OR_ENTRY(p->pNode->Clone(pPool));
        pLast->pNext = pEntry;
        pLast = pEntry;
    }
    return new (pPool) COr(pFirst);
}

// 76b8af5d: the plan of a disjunction grouped by key: seek the key of each group, then the group's
// terms (the rest of the groups when the seek fails)
static CPlanNode* BuildKeyedPlan(PARAM_INFO* pInfo, CPool* pPool, OR_ENTRY* pGroup)
{
    OR_ENTRY* pNextGroup = pGroup;
    for (int n = pGroup->cRank; n > 0; n--)
        pNextGroup = pNextGroup->pNext;

    CPlanNode* pRest = NULL;
    if (pNextGroup != NULL)
        pRest = BuildKeyedPlan(pInfo, pPool, pNextGroup);

    CPlanNode* pPlan = pGroup->pNode->CompilePlan(pInfo, pPool, FALSE, pRest, pRest);
    OR_ENTRY* p = pGroup->pNext;
    for (int n = pGroup->cRank - 1; n > 0; n--)
    {
        pPlan = p->pNode->CompilePlan(pInfo, pPool, TRUE, pRest, pPlan);
        p = p->pNext;
    }

    QUERY_TERM* pKey = (QUERY_TERM*)pPool->Alloc(sizeof(QUERY_TERM));
    pGroup->pNode->AddTerm(pInfo, pPool, pKey);
    return new (pPool) CSeekNode(pPlan, pRest, pKey);
}

// 76b8b0a2
CPlanNode* COr::Compile(PARAM_INFO* pInfo, CPool* pPool)
{
    if (m_fKeyed)
        return BuildKeyedPlan(pInfo, pPool, m_pHead);

    CPlanNode* pNext = new (pPool) CNextRowNode();
    pNext->SetTrue(CompilePlan(pInfo, pPool, m_fKeyed, pNext, pNext));
    return pNext;
}

// 76b8ae3a: the terms one after the other, each one's failure to the next
CPlanNode* COr::CompilePlan(PARAM_INFO* pInfo, CPool* pPool, BOOLEAN fKeyed,
                            CPlanNode* pTrue, CPlanNode* pFalse)
{
    if (fKeyed)
        return NULL;

    OR_ENTRY* p = m_pHead;
    CPlanNode* pFirst = p->pNode->CompilePlan(pInfo, pPool, FALSE, pTrue, NULL);
    CPlanNode* pLast = pFirst;
    for (p = p->pNext; p != NULL; p = p->pNext)
    {
        CPlanNode* pPlan = p->pNode->CompilePlan(pInfo, pPool, FALSE, pTrue, NULL);
        pLast->SetFalse(pPlan);
        pLast = pPlan;
    }
    pLast->SetFalse(pFalse);
    return pFirst;
}

// 76b8a74a
void COr::AddComparison(CComparison* pComparison, CPool* pPool)
{
    OR_ENTRY* pEntry = new (pPool) OR_ENTRY(pComparison);
    if (pComparison->m_op == QOP_EQ && pComparison->m_pColumn->m_iColumn == 0)
        InsertByKey(pEntry, pComparison->m_pValue);
    else
        PushFront(pEntry);
}

// 76b8a7b0
void COr::AddAnd(CAnd* pAnd, CPool* pPool)
{
    OR_ENTRY* pEntry = new (pPool) OR_ENTRY(pAnd);
    if (pAnd->m_pKey != NULL)
        InsertByKey(pEntry, pAnd->m_pKey);
    else
        PushFront(pEntry);
}

// 76b8a6ff: before the first entry of the same key
void COr::InsertByKey(OR_ENTRY* pEntry, CLiteral* pKey)
{
    OR_ENTRY* pPrev = NULL;
    OR_ENTRY* p = m_pHead;

    while (p != NULL && !p->pNode->HasKey(pKey))
    {
        pPrev = p;
        p = p->pNext;
    }
    pEntry->pNext = p;
    pEntry->cRank = p != NULL ? p->cRank + 1 : 1;
    if (pPrev == NULL)
        m_pHead = pEntry;
    else
        pPrev->pNext = pEntry;
}

// ---- the parse ----------------------------------------------------------------------------------
// What the parser builds (16 bytes on the stack of CQueryParser::Parse): the expression, in a pool
// that goes when the parse is over.
class CParseTree
{
public:
    CParseTree() : m_dwReserved(0), m_pRoot(NULL), m_pool(0x400) { }                 // 76b8a5ac
    ~CParseTree() { }                                                                // 76b8a5c7

    void SetRoot(CExpr* pRoot) { m_pRoot = pRoot; }                                  // 76b8b2ea
    CPlanNode* Compile(PARAM_INFO* pInfo, CPool* pPool);                             // 76b8a5cf

    DWORD m_dwReserved;                     // +00 (no use)
    CExpr* m_pRoot;                         // +04 NULL for ALL
    CPool m_pool;                           // +08
};

// 76b8a5cf: the plan of the expression in the pool of the query; for ALL, every row is accepted
CPlanNode* CParseTree::Compile(PARAM_INFO* pInfo, CPool* pPool)
{
    if (m_pRoot != NULL)
        return m_pRoot->Compile(pInfo, pPool);

    CPlanNode* pNext = new (pPool) CNextRowNode();
    pNext->SetTrue(new (pPool) CAcceptNode(pNext));
    return pNext;
}

// The parser (52 bytes on the stack of CQueryParser::Parse)
class CParser : public CLexer
{
public:
    CParser(PARAM_INFO* pInfo, LPCWSTR pszCriteria, CParseTree* pTree,
            int* pErrorIndex);                                                       // 76b8a2ba

    HRESULT Parse();                                                                 // 76b8a52a

private:
    BOOLEAN ParseOr(CExpr** ppExpr, BOOLEAN fNot);                                   // 76b8a3db
    BOOLEAN ParseAnd(CExpr** ppExpr, BOOLEAN fNot);                                  // 76b8a2ec
    BOOLEAN ParseNot(CExpr** ppExpr, BOOLEAN fNot);                                  // 76b89fcc
    BOOLEAN ParsePrimary(CExpr** ppExpr, BOOLEAN fNot);                              // 76b8a441
    BOOLEAN ParseOperator(int* pOp, BOOLEAN fNot);                                   // 76b8a00a
    BOOLEAN ParseComparison(CExpr** ppExpr, CColumnRef* pColumn, int op,
                            BOOLEAN fNot);                                           // 76b8a352
    BOOLEAN ParseValueList(CExpr** ppExpr, CColumnRef* pColumn, int op,
                           BOOLEAN fNot);                                            // 76b8a1dc
    BOOLEAN ParseValue(CLiteral** ppValue, int iColumn);                             // 76b8a07e

    CParseTree* m_pTree;                    // +20
    CPool* m_pPool;                         // +24
    PARAM_INFO* m_pInfo;                    // +28
    int* m_pErrorIndex;                     // +2c
    HRESULT m_hr;                           // +30 the error of a failed parse
};

// 76b8a2ba
CParser::CParser(PARAM_INFO* pInfo, LPCWSTR pszCriteria, CParseTree* pTree, int* pErrorIndex)
    : CLexer(pszCriteria)
{
    m_pTree = pTree;
    m_pPool = &pTree->m_pool;
    m_pInfo = pInfo;
    m_pErrorIndex = pErrorIndex;
    m_hr = EVENT_E_QUERYSYNTAX;
}

// 76b8a52a
HRESULT CParser::Parse()
{
    int token = NextToken();
    if (token != TOK_ERROR)
    {
        CExpr* pRoot = NULL;
        BOOLEAN fOk;
        if (token == TOK_ALL)
            fOk = NextToken() != TOK_ERROR;
        else
            fOk = ParseOr(&pRoot, FALSE);
        if (fOk && m_token == TOK_END)
        {
            m_pTree->SetRoot(pRoot);
            return S_OK;
        }
    }
    *m_pErrorIndex = (int)(m_pszToken - m_pszStart);
    return m_hr;
}

// 76b8a3db
BOOLEAN CParser::ParseOr(CExpr** ppExpr, BOOLEAN fNot)
{
    if (!ParseAnd(ppExpr, fNot))
        return FALSE;
    while (m_token == TOK_OR)
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        CExpr* pRight = NULL;
        if (!ParseAnd(&pRight, fNot))
            return FALSE;
        *ppExpr = (*ppExpr)->Combine(pRight, fNot ? QOP_AND : QOP_OR, m_pPool);
    }
    return TRUE;
}

// 76b8a2ec
BOOLEAN CParser::ParseAnd(CExpr** ppExpr, BOOLEAN fNot)
{
    if (!ParseNot(ppExpr, fNot))
        return FALSE;
    while (m_token == TOK_AND)
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        CExpr* pRight = NULL;
        if (!ParseNot(&pRight, fNot))
            return FALSE;
        *ppExpr = (*ppExpr)->Combine(pRight, fNot ? QOP_OR : QOP_AND, m_pPool);
    }
    return TRUE;
}

// 76b89fcc
BOOLEAN CParser::ParseNot(CExpr** ppExpr, BOOLEAN fNot)
{
    while (m_token == TOK_NOT)
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        fNot = !fNot;
    }
    return ParsePrimary(ppExpr, fNot) != FALSE;
}

// 76b8a441: a comparison, or an expression in parentheses
BOOLEAN CParser::ParsePrimary(CExpr** ppExpr, BOOLEAN fNot)
{
    if (m_token == TOK_IDENTIFIER)
    {
        int i;
        for (i = 0; i < m_pInfo->numColumns; i++)
        {
            if (wcscmp(m_value.str.psz, m_pInfo->columns[i].pszName) == 0)
                break;
        }
        if (i < m_pInfo->numColumns)
        {
            CColumnRef* pColumn = new (m_pPool) CColumnRef(i, m_value.str.psz,
                                                           m_value.str.cch, m_pPool);
            if (pColumn != NULL)
            {
                if (NextToken() == TOK_ERROR)
                    return FALSE;
                int op;
                if (!ParseOperator(&op, fNot))
                    return FALSE;
                if (!ParseComparison(ppExpr, pColumn, op, fNot))
                    return FALSE;
                return TRUE;
            }
        }
        m_hr = EVENT_E_QUERYFIELD;
        return FALSE;
    }

    if (m_token == TOK_LPAREN)
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        if (!ParseOr(ppExpr, fNot))
            return FALSE;
        if (m_token != TOK_RPAREN)
            return FALSE;
        return NextToken() != TOK_ERROR;
    }

    return FALSE;
}

// 76b8a00a
BOOLEAN CParser::ParseOperator(int* pOp, BOOLEAN fNot)
{
    switch (m_token)
    {
    case TOK_EQ:    *pOp = QOP_EQ; break;
    case TOK_NE:    *pOp = QOP_NE; break;
    case TOK_LT:    *pOp = QOP_LT; break;
    case TOK_LE:    *pOp = QOP_LE; break;
    case TOK_GT:    *pOp = QOP_GT; break;
    case TOK_GE:    *pOp = QOP_GE; break;
    default:
        return FALSE;
    }
    if (fNot)
        *pOp = ~*pOp;
    return NextToken() != TOK_ERROR;
}

// 76b8a352: "op value" or "op (value AND/OR value ...)"
BOOLEAN CParser::ParseComparison(CExpr** ppExpr, CColumnRef* pColumn, int op, BOOLEAN fNot)
{
    if (m_token == TOK_LPAREN)
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        if (!ParseValueList(ppExpr, pColumn, op, fNot))
            return FALSE;
        if (m_token != TOK_RPAREN)
            return FALSE;
        return NextToken() != TOK_ERROR;
    }

    CLiteral* pValue = NULL;
    if (!ParseValue(&pValue, pColumn->m_iColumn))
        return FALSE;
    *ppExpr = new (m_pPool) CComparison(pColumn, pValue, op);
    return TRUE;
}

// 76b8a1dc: values joined by the AND or OR that follows the first one (the same all along)
BOOLEAN CParser::ParseValueList(CExpr** ppExpr, CColumnRef* pColumn, int op, BOOLEAN fNot)
{
    CLiteral* pValue = NULL;
    if (!ParseValue(&pValue, pColumn->m_iColumn))
        return FALSE;
    *ppExpr = new (m_pPool) CComparison(pColumn, pValue, op);

    int token = m_token;
    int opJoin;
    if (token == TOK_OR)
        opJoin = QOP_OR;
    else if (token == TOK_AND)
        opJoin = QOP_AND;
    else
        return TRUE;
    if (fNot)
        opJoin = ~opJoin;

    do
    {
        if (NextToken() == TOK_ERROR)
            return FALSE;
        if (!ParseValue(&pValue, pColumn->m_iColumn))
            return FALSE;
        CExpr* pRight = new (m_pPool) CComparison(pColumn, pValue, op);
        *ppExpr = (*ppExpr)->Combine(pRight, opJoin, m_pPool);
    } while (m_token == token);

    return TRUE;
}

// 76b8a07e: a value of the field's type
BOOLEAN CParser::ParseValue(CLiteral** ppValue, int iColumn)
{
    VARTYPE vt = m_pInfo->columns[iColumn].vt;
    BOOL fGuid = FALSE;

    *ppValue = NULL;
    switch (m_token)
    {
    case TOK_TRUE:
        if (vt != VT_BOOL && vt != VT_I4)
            goto mismatch;
        *ppValue = new (m_pPool) CLiteral((BOOLEAN)TRUE);
        break;

    case TOK_FALSE:
        if (vt != VT_BOOL && vt != VT_I4)
            goto mismatch;
        *ppValue = new (m_pPool) CLiteral((BOOLEAN)FALSE);
        break;

    case TOK_NULL:
        *ppValue = new (m_pPool) CLiteral();
        break;

    case TOK_STRING:
        if (vt != VT_BSTR && vt != VT_LPWSTR)
        {
            if (vt != VT_CLSID)
                goto mismatch;
            fGuid = TRUE;
        }
        *ppValue = new (m_pPool) CLiteral(fGuid, m_value.str.psz, m_value.str.cch, m_pPool);
        break;

    case TOK_GUID:
        if (vt == VT_CLSID)
            fGuid = TRUE;
        else if (vt != VT_BSTR)
            goto mismatch;
        *ppValue = new (m_pPool) CLiteral(fGuid, m_value.str.psz, m_value.str.cch, m_pPool);
        break;

    case TOK_NUMBER:
        if (!((vt >= VT_I2 && vt <= VT_I4) || (vt >= VT_I1 && vt <= VT_UINT)))
            goto mismatch;
        *ppValue = new (m_pPool) CLiteral(m_value.ll);
        break;

    default:
        *ppValue = NULL;
        return FALSE;
    }

    if (*ppValue == NULL)
    {
mismatch:
        m_hr = TYPE_E_TYPEMISMATCH;
        return FALSE;
    }
    return NextToken() != TOK_ERROR;
}

// ---- the parsed query (vtable 76b78144) ---------------------------------------------------------
class CParsedQuery : public IQuery
{
public:
    CParsedQuery(CParseTree* pTree, PARAM_INFO* pInfo);                              // 76b8b32b
    ~CParsedQuery() { }                                                              // 76b8b1c6

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b8b1d4
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b8b301
    STDMETHOD(Evaluate)(IQueryRowSource* pSource);                                   // 76b8b231

private:
    LONG m_cRef;                            // +04
    CPlanNode* m_pPlan;                     // +08
    CPool m_pool;                           // +0c the plan's nodes and terms
};

// 76b8b32b
CParsedQuery::CParsedQuery(CParseTree* pTree, PARAM_INFO* pInfo)
    : m_cRef(1), m_pool(0x400)
{
    m_pPlan = pTree->Compile(pInfo, &m_pool);
}

// 76b8b1d4. Note: no AddRef (the binary's).
STDMETHODIMP CParsedQuery::QueryInterface(REFIID riid, void** ppv)
{
    *ppv = NULL;
    if (riid != IID_IUnknown && riid != IID_IQuery)
        return E_NOINTERFACE;
    *ppv = this;
    return S_OK;
}

// 76b8985c (the same code as CQueryParser::AddRef)
STDMETHODIMP_(ULONG) CParsedQuery::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8b301
STDMETHODIMP_(ULONG) CParsedQuery::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}

// 76b8b231
STDMETHODIMP CParsedQuery::Evaluate(IQueryRowSource* pSource)
{
    CPlanNode* pNode = m_pPlan;
    if (pNode == NULL)
        return E_OUTOFMEMORY;
    do
        pNode = pNode->Evaluate(pSource);
    while (pNode != NULL);
    return S_OK;
}

// ---- the parser object (vtable 76b77f9c) --------------------------------------------------------

// 76b8981b. Note: no AddRef (the binary's).
STDMETHODIMP CQueryParser::QueryInterface(REFIID riid, void** ppv)
{
    *ppv = NULL;
    if (riid != IID_IUnknown && riid != IID_IQueryParser)
        return E_NOINTERFACE;
    *ppv = this;
    return S_OK;
}

// 76b8985c
STDMETHODIMP_(ULONG) CQueryParser::AddRef()
{
    return InterlockedIncrement(&m_cRef);
}

// 76b8988a
STDMETHODIMP_(ULONG) CQueryParser::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (cRef == 0)
        delete this;
    return cRef;
}

// 76b898b4
STDMETHODIMP CQueryParser::Parse(PARAM_INFO* pInfo, LPCWSTR pszCriteria, IQuery** ppQuery,
                                 int* pErrorIndex)
{
    *pErrorIndex = 0;
    *ppQuery = NULL;

    CParseTree tree;
    CParser parser(pInfo, pszCriteria, &tree, pErrorIndex);
    HRESULT hr = parser.Parse();
    if (SUCCEEDED(hr))
    {
        *ppQuery = new CParsedQuery(&tree, pInfo);
        if (*ppQuery == NULL)
            hr = E_OUTOFMEMORY;
    }
    return hr;
}

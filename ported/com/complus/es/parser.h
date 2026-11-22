//
// parser.h: the query engine of COM+ Events (queryengine\parser.cpp and pool.cpp of the original
// tree): the language of the criteria of the event system (IEventSystem::Query, Store/Remove
// criteria, a subscription's FilterCriteria, the publisher's default queries), its parser, and the
// parsed query that is evaluated against the rows of a source: the registry tables of tier 3, the
// parameters of a call for the firing agent.
//
// Reconstructed from es.dll of XP SP1 (76b897e9-76b8b4ce; no tree has the source). The interfaces
// are es.dll's own and never marshaled; their ids are those the QueryInterface methods compare
// (and a third one of the same series the image has), their names are ours.
//
// The language: "ALL", or an expression of comparisons "Field op value" joined by AND (&), OR (|),
// NOT (!, ~) and parentheses, where op is =, ==, !=, ~=, <>, <, <=, >, >= and a value is a string in
// ' or " (\' and \" escape a quote), a {GUID}, a number (64-bit, with a sign), TRUE, FALSE or NULL;
// "Field op (v1 OR v2 ...)" compares the field with each value. The parser turns the expression
// into a disjunction of conjunctions of terms and compiles it into a small program of plan nodes
// that walks the rows of the source.
//

#ifndef _PARSER_H_
#define _PARSER_H_

#include "pool.h"

// ---- the operators of a term (QUERY_TERM::op) and of the combinations ---------------------------
// NOT of an operator is its complement (~op): NOT (a < b) is a >= b, NOT AND is OR.
#define QOP_EQ          1               // =, ==
#define QOP_LT          2               // <
#define QOP_GT          3               // >
#define QOP_NE          (~QOP_EQ)       // -2: !=, ~=, <>
#define QOP_GE          (~QOP_LT)       // -3: >=
#define QOP_LE          (~QOP_GT)       // -4: <=
#define QOP_AND         4
#define QOP_OR          (~QOP_AND)      // -5

// ---- the fields a criteria may name -----------------------------------------------------------
// A field: its name and its type (VT_BSTR, VT_LPWSTR, VT_CLSID, VT_BOOL, VT_I4...). dwFlags is the
// user's (the firing agent: QCOL_* below); the query engine reads only the name and the type.
struct QUERY_COLUMN
{
    LPWSTR pszName;                         // +00
    VARTYPE vt;                             // +04
    DWORD dwFlags;                          // +08
};

// The fields of a source ("_paramInfo.numColumns" of the firing agent's assertion)
struct PARAM_INFO
{
    int numColumns;                         // +00
    QUERY_COLUMN* columns;                  // +04
};

// A term the rows are tested with: field op value. The value is a PROPVARIANT of the field's kind:
// VT_LPWSTR (a string), VT_CLSID (puuid), VT_I8 (a number), VT_BOOL, VT_EMPTY (NULL).
struct QUERY_TERM
{
    ULONG iColumn;                          // +00
    PROPVARIANT value;                      // +08
    int op;                                 // +18 QOP_EQ...QOP_LE
};

// ---- the interfaces ---------------------------------------------------------------------------
extern const IID IID_IQuery;                // {40dc2ae8-7f2c-11d2-a3f3-3078302c2030}
extern const IID IID_IQueryParser;          // {40dc2ae9-7f2c-11d2-a3f3-3078302c2030}
extern const IID IID_IQueryRowSource;       // {40dc2aea-7f2c-11d2-a3f3-3078302c2030} (no use)

// The rows a query runs on (implemented by the user of the query on its stack: the call frame of
// the firing agent, the table cursor of tier 3; QueryInterface is E_NOTIMPL there, AddRef and
// Release return 1). A plan calls MoveNext, then for the current row Seek / Evaluate and Accept /
// Reject, until MoveNext says there is no more row.
struct IQueryRowSource : public IUnknown
{
    // to the next row: S_OK, or S_FALSE when there is none left
    STDMETHOD(MoveNext)() = 0;
    // S_OK when the current row's field iColumn equals the key (a keyed plan's lookup)
    STDMETHOD(Seek)(ULONG iColumn, PROPVARIANT* pvarKey) = 0;
    // the current row matches / does not match
    STDMETHOD(Accept)() = 0;
    STDMETHOD(Reject)() = 0;
    // S_OK when the current row satisfies all the terms, S_FALSE when not (the row is accepted or
    // rejected by that as well); another failure ends the plan
    STDMETHOD(Evaluate)(ULONG cTerms, QUERY_TERM* pTerms) = 0;
    // not called by the query engine; E_NOTIMPL in both of es.dll's sources
    STDMETHOD(Unused)(void* pv1, void* pv2) = 0;
};

// A parsed query (vtable 76b77f9c's Parse makes them; vtable 76b78144). Note: its QueryInterface
// does not AddRef (the binary's).
struct IQuery : public IUnknown
{
    // runs the plan over the rows of the source; E_OUTOFMEMORY when the plan could not be made
    STDMETHOD(Evaluate)(IQueryRowSource* pSource) = 0;
};

// The parser (vtable 76b77f9c). Users have it on their stack (CQueryParser below).
struct IQueryParser : public IUnknown
{
    // parses pszCriteria naming the fields of pInfo. EVENT_E_QUERYSYNTAX (a bad expression),
    // EVENT_E_QUERYFIELD (an unknown field) or TYPE_E_TYPEMISMATCH (a value that does not suit
    // the field), with *pErrorIndex the character where the parser stopped; S_OK and *ppQuery else.
    STDMETHOD(Parse)(PARAM_INFO* pInfo, LPCWSTR pszCriteria, IQuery** ppQuery,
                     int* pErrorIndex) = 0;
};

class CQueryParser : public IQueryParser
{
public:
    CQueryParser() : m_cRef(0) { }                                                   // 76b89932
    // 76b89814 is its destructor's vtable reset: no destructor is declared here, so that users
    // with __try (table.cpp, the firing agent) may have the parser on their stack (C2712)

    STDMETHOD(QueryInterface)(REFIID riid, void** ppv);                              // 76b8981b
    STDMETHOD_(ULONG, AddRef)();                                                     // 76b8985c
    STDMETHOD_(ULONG, Release)();                                                    // 76b8988a
    STDMETHOD(Parse)(PARAM_INFO* pInfo, LPCWSTR pszCriteria, IQuery** ppQuery,
                     int* pErrorIndex);                                              // 76b898b4

private:
    LONG m_cRef;                            // +04
};

#endif // _PARSER_H_

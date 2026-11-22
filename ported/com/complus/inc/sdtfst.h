//
// sdtfst.h: the fast cache of the Simple Tables v1 (comcat\sdtfst of the COM+ tree, which no tree has):
// the in-memory, marshallable table cache the data tables and logic tables of the COM+ catalog are
// built on (clbcatq.dll, catsrvut.dll). Written after the x86 XP SP1 clbcatq.dll (sdtfst.cpp,
// 7701c13d-7701e8b4) with the 2002 descendant of the code, inetsrv\iis\config\src\core\fastcache and
// src\inc\sdtfst.h of the XP tree (Simple Tables v2, where the cache and the cursor became one
// cursorless CMemoryTable), as the model for the names.
//
// A table implementation holds a CSimpleDataTableCursor and delegates the ISimpleTableRead/Write/
// Control/Marshall methods to it (the Internal* methods); the cursor holds a reference on the cache,
// which CloneCursor shares between cursors.
//
// Layout (x86): the cache is 0x60 bytes, the cursor 0x18; the offsets are in the comments.
//

#ifndef _SDTFST_H_
#define _SDTFST_H_

#include <windows.h>
#include <objbase.h>
#include <oledb.h>
#include "sdtread.h"

// The column data offsets of a row (ColumnDataOffsets of the v2 header, the same in v1)
typedef struct
{
	WORD    obStatus;       // offset in bytes to the column's status
	WORD    oulSize;        // offset in ULONGs to the column's size (~0: the size is known by the type or meta)
	ULONG   opvValue;       // offset in void*s to the column's value
} ColumnDataOffsets;

// The internal column meta flags the cache adds to its copy of the column meta (SetupMeta)
#define fST_COLUMNI_UNKNOWNSIZE     0x00020000L     // DBTYPE_BYTES of no fixed length: its size is kept in the row
#define fST_COLUMNI_VARIABLESIZE    0x00040000L     // BYTES or WSTR of no fixed length: the row holds a pointer or an index to the data
#define fST_COLUMNI_NULLABLEFIXED   0x00080000L     // fixed length, nullable: its size is 0 when it is NULL

// The cache states (m_fCache; the low bits as v2's fCACHE_*)
#define fCACHE_METAINITIALIZED      0x00000001      // the cache meta is initialized
#define fCACHE_LOADING              0x00000002      // the cache is loading clean
#define fCACHE_READY                0x00000004      // the cache is ready for external use
#define fCACHE_INVALID              0x00000008      // the cache is invalid
#define fCACHE_CONTINUING           0x00000010      // the cache is continuing from a prior loading

// The cursor states (m_fCursor)
#define eCURSOR_READ                0               // designates the read cursor
#define eCURSOR_WRITE               1               // designates the write cursor
#define fCURSOR_READ_BEFOREFIRST    0x01            // the read cursor is right before the first row
#define fCURSOR_READ_ATLAST         0x02            // the read cursor is at the last row
#define fCURSOR_WRITE_BEFOREFIRST   0x10            // the write cursor is right before the first row
#define fCURSOR_WRITE_ATLAST        0x20            // the write cursor is at the last row
#define fCURSOR_ADDING              0x80            // the cursor added a row to the write cache but has not set it

// The status of a column value in a row (the low three bits are the fST_COLUMNSTATUS_* flags)
#define fCOLUMNSTATUS_READINDEX     0x10            // the value is an index into the read vardata
#define fCOLUMNSTATUS_WRITEINDEX    0x20            // the value is an index into the write vardata

// The comparison of InternalMatchValues
#define eMATCH_EQUAL                0               // TRUE if the values are the same
#define eMATCH_COMPARE              1               // 0 if the values are the same (else non-zero, ordered for GUIDs and strings)

// -------------------------------------------------------------------------------------------------
// CSimpleDataTableCache: the cache (shared by the cursors on it, reference counted)
// -------------------------------------------------------------------------------------------------
class CSimpleDataTableCache
{
public:
	CSimpleDataTableCache();
	~CSimpleDataTableCache();

	HRESULT SetupMeta(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas);

	void    CleanupCaches();
	HRESULT ResizeCache(DWORD i_fCache, ULONG i_cbNewSize);
	void    CleanupReadCache();
	void    CleanupWriteCache();
	void    CleanupErrorCache();
	HRESULT ShrinkWriteCache();
	HRESULT AddRowToWriteCache(ULONG* o_piRow, LPVOID* o_ppvRow);
	HRESULT AddVarDataToWriteCache(ULONG i_cb, LPVOID i_pv, ULONG* o_pib);
	HRESULT AddErrorToErrorCache(STErr* i_pSTErr);
	void    BeginReadCacheLoading();
	void    ContinueReadCacheLoading();
	void    EndReadCacheLoading();

	BOOL    InternalMatchValues(DWORD i_eMatch, DWORD i_dbType, ULONG i_cb1, ULONG i_cb2, LPVOID i_pv1, LPVOID i_pv2);

	// offsets and pointers of the parts of a row
	ULONG   cDataTotalParts()                               { return m_cStatusParts + m_cUnknownSizes + m_cValueParts; }
	ULONG   cbDataTotalParts()                              { return cDataTotalParts() * sizeof(LPVOID); }
	ULONG   cbWriteRow()                                    { return (m_fCache & fCACHE_LOADING) ? cbDataTotalParts() : cbDataTotalParts() + sizeof(DWORD); }
	BYTE*   pbDataStatusPart(LPVOID i_pv, ULONG i_iColumn)  { return ((BYTE*) i_pv) + m_acoloffsets[i_iColumn].obStatus; }
	LPVOID* ppvDataValuePart(LPVOID i_pv, ULONG i_iColumn)  { return ((LPVOID*) i_pv) + m_acoloffsets[i_iColumn].opvValue; }
	ULONG*  pulDataSizePart(LPVOID i_pv, ULONG i_iColumn);
	LPVOID  pvVarDataFromIndex(BYTE i_statusIndex, LPVOID i_pv, ULONG i_iColumn);

	DWORD               m_fTable;               // +00 the level of service of the table
	ULONG               m_cColumns;             // +04
	ULONG               m_cUnknownSizes;        // +08 the count of size parts of a row
	ULONG               m_cStatusParts;         // +0c the count of status parts (DWORDs) of a row
	ULONG               m_cValueParts;          // +10 the count of value parts (DWORDs) of a row
	SimpleColumnMeta*   m_acolmetas;            // +14
	ColumnDataOffsets*  m_acoloffsets;          // +18
	DWORD               m_fCache;               // +1c fCACHE_* | the fST_MCACHE_* of the marshalled (unowned) blocks
	LONG                m_cRef;                 // +20 the cursors on the cache
	ULONG               m_cReadRows;            // +24
	ULONG               m_cmaxReadRows;         // +28
	LPVOID              m_pvReadCache;          // +2c the rows
	ULONG               m_cbReadVarData;        // +30
	ULONG               m_cbmaxReadVarData;     // +34
	LPVOID              m_pvReadVarData;        // +38
	ULONG               m_cWriteRows;           // +3c
	ULONG               m_cmaxWriteRows;        // +40
	LPVOID              m_pvWriteCache;         // +44
	ULONG               m_cbWriteVarData;       // +48
	ULONG               m_cbmaxWriteVarData;    // +4c
	LPVOID              m_pvWriteVarData;       // +50
	ULONG               m_cErrs;                // +54
	ULONG               m_cmaxErrs;             // +58
	LPVOID              m_pvErrs;               // +5c
};

// -------------------------------------------------------------------------------------------------
// CSimpleDataTableCursor: a cursor on a cache (what a table implementation holds)
// -------------------------------------------------------------------------------------------------
class CSimpleDataTableCursor
{
public:
	CSimpleDataTableCursor();
	~CSimpleDataTableCursor();

// creating the cache (GetTable of a data table)
	HRESULT InternalSimpleInitialize();

// ISimpleTableRead
	HRESULT InternalRestartRow();
	HRESULT InternalMoveToNextRow();
	HRESULT InternalMoveToRowByIndex(ULONG i_iRow);
	HRESULT InternalMoveToRowByIdentity(ULONG* i_acb, LPVOID* i_apv);
	HRESULT InternalGetColumn(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, LPVOID* o_ppv);
	HRESULT InternalGetTableMeta(ULONG* o_pcRows, ULONG* o_pcColumns);
	HRESULT InternalGetColumnMeta(ULONG i_iColumn, ULONG* o_pdbType, ULONG* o_pcbSize, ULONG* o_pfMeta);
	HRESULT InternalCloneCursor(CSimpleDataTableCursor* o_pCursor);

// ISimpleTableWrite
	HRESULT InternalPreUpdateStore();
	HRESULT InternalPostUpdateStore();
	HRESULT InternalRestartWriteRow();
	HRESULT InternalMoveToNextWriteRow(ULONG* o_peAction);
	HRESULT InternalAddRowForInsert();
	HRESULT InternalAddRowForUpdate();
	HRESULT InternalAddRowForDelete();
	HRESULT InternalSetRow();
	HRESULT InternalGetWriteColumn(ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv);
	HRESULT InternalSetWriteColumn(ULONG i_iColumn, ULONG i_cb, LPVOID i_pv);

// ISimpleTableControl
	HRESULT InternalShapeCache(DWORD i_fTable, ULONG i_cColumns, SimpleColumnMeta* i_acolmetas);
	HRESULT InternalPrePopulateCache(DWORD i_fControl);
	HRESULT InternalPostPopulateCache();
	HRESULT InternalSetWriteRowAction(DWORD i_eAction);
	HRESULT InternalChangeWriteColumnStatus(ULONG i_iColumn, DWORD i_fStatus);
	HRESULT InternalResumeAddingWriteRow();
	HRESULT InternalGetDetailedErrorCount(ULONG* o_pcErrs);
	HRESULT InternalGetDetailedError(ULONG i_iErr, STErr* o_pSTErr);
	HRESULT InternalAddDetailedError(STErr* i_pSTErr);

// ISimpleTableMarshall
	HRESULT InternalSupplyMarshallable(DWORD i_fCaches, char** o_ppv1, ULONG* o_pcb1, char** o_ppv2, ULONG* o_pcb2,
				char** o_ppv3, ULONG* o_pcb3, char** o_ppv4, ULONG* o_pcb4, char** o_ppv5, ULONG* o_pcb5);
	HRESULT InternalConsumeMarshallable(DWORD i_fCaches, char* i_pv1, ULONG i_cb1, char* i_pv2, ULONG i_cb2,
				char* i_pv3, ULONG i_cb3, char* i_pv4, ULONG i_cb4, char* i_pv5, ULONG i_cb5);

	CSimpleDataTableCache*  m_pCSDTCache;   // +00
	BYTE                    m_fCursor;      // +04
	LPVOID                  m_pvReadRow;    // +08
	ULONG                   m_iReadRow;     // +0c
	LPVOID                  m_pvWriteRow;   // +10
	ULONG                   m_iWriteRow;    // +14

private:
	void    InitCursor();
	void    ContinueCursor();
	void    SetWriteRowActionPart(DWORD i_eAction);
	HRESULT RestartEitherRow(DWORD i_eReadOrWrite);
	HRESULT MoveToEitherRowByIndex(DWORD i_eReadOrWrite, ULONG i_iRow);
	HRESULT GetEitherColumn(DWORD i_eReadOrWrite, ULONG i_iColumn, ULONG* o_pfStatus, ULONG* o_pdbType, ULONG* o_pcb, LPVOID* o_ppv);
	HRESULT AddWriteRow(DWORD i_eAction);
	HRESULT CopyWriteRowFromReadRow();
};

#endif // _SDTFST_H_

//
// espartitionutil.cpp: the keys of the objects of COM+ Events with partitions (shared\espartitionutil.cpp
// of es.dll's tree): "ID-PARTITIONID-APPLICATIONID", each part a GUID string of 38 characters, GUID_NULL
// for an empty one. Written after es.dll of XP SP1 (76b8ca97, 76b8cb11, 76b8cbe0).
//

#include "es.h"

#define GUID_CCH    38

// 76b8cb11
void EsMakePartitionedID(LPCWSTR pszID, LPCWSTR pszPartitionID, LPCWSTR pszApplicationID,
                         LPWSTR pszOut)
{
    ES_CHECK_PTR(pszID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszPartitionID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszApplicationID, ES_CAT_TIER1);
    ES_CHECK_PTR(pszOut, ES_CAT_TIER1);

    LPOLESTR pszNull = NULL;
    StringFromCLSID(GUID_NULL, &pszNull);
    pszOut[0] = L'\0';
    wcscat(pszOut, pszID);
    wcscat(pszOut, L"-");
    wcscat(pszOut, wcslen(pszPartitionID) > 0 ? pszPartitionID : pszNull);
    wcscat(pszOut, L"-");
    wcscat(pszOut, wcslen(pszApplicationID) > 0 ? pszApplicationID : pszNull);
    CoTaskMemFree(pszNull);
}

// 76b8ca97 (the fields are taken by value, as the binary has them: a VT_EMPTY one is GUID_NULL; the
// ID is taken as it is when not empty)
void EsMakePartitionedIDFromFields(PROPVARIANT varID, PROPVARIANT varPartitionID,
                                   PROPVARIANT varApplicationID, LPWSTR pszOut)
{
    LPOLESTR pszNull = NULL;
    StringFromCLSID(GUID_NULL, &pszNull);
    pszOut[0] = L'\0';
    if (varID.vt != VT_EMPTY)
        wcscat(pszOut, varID.bstrVal);
    wcscat(pszOut, L"-");
    wcscat(pszOut, varPartitionID.vt != VT_EMPTY ? varPartitionID.bstrVal : pszNull);
    wcscat(pszOut, L"-");
    wcscat(pszOut, varApplicationID.vt != VT_EMPTY ? varApplicationID.bstrVal : pszNull);
    CoTaskMemFree(pszNull);
}

// 76b8cbe0 (the binary writes the ID part without checking pszID; the partition and the
// application only when the key is long enough to have them)
void EsSplitPartitionedID(LPCWSTR pszKey, LPWSTR pszID, LPWSTR pszPartitionID,
                          LPWSTR pszApplicationID)
{
    size_t cch = wcslen(pszKey);
    memcpy(pszID, pszKey, GUID_CCH * sizeof(WCHAR));
    pszID[GUID_CCH] = L'\0';
    if (pszPartitionID != NULL)
    {
        pszPartitionID[0] = L'\0';
        if (cch > GUID_CCH)
        {
            memcpy(pszPartitionID, pszKey + GUID_CCH + 1, GUID_CCH * sizeof(WCHAR));
            pszPartitionID[GUID_CCH] = L'\0';
        }
    }
    if (pszApplicationID != NULL)
    {
        pszApplicationID[0] = L'\0';
        if (cch > 2 * GUID_CCH + 1)
        {
            memcpy(pszApplicationID, pszKey + 2 * (GUID_CCH + 1), GUID_CCH * sizeof(WCHAR));
            pszApplicationID[GUID_CCH] = L'\0';
        }
    }
}

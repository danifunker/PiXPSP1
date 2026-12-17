/*
 * winecompat-iid.c: beside winecompat.c, in an object of its own. Interface identifiers of dispex.idl that
 * the uuid.lib of the XP tree does not hold and Wine's dispex.dll (the proxies and stubs of IDispatchEx
 * and its companions) names: ICanHandleException, IProvideRuntimeContext.
 */

typedef struct { unsigned long a; unsigned short b, c; unsigned char d[8]; } PIXP_GUID;

const PIXP_GUID IID_ICanHandleException =
    { 0xc5598e60, 0xb307, 0x11d1, { 0xb2, 0x7d, 0x00, 0x60, 0x08, 0xc3, 0xfb, 0xfb } };
const PIXP_GUID IID_IProvideRuntimeContext =
    { 0x10e2414a, 0xec59, 0x49d2, { 0xbc, 0x51, 0x5a, 0xdd, 0x2c, 0x36, 0xfe, 0xbc } };

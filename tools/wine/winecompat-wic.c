/*
 * winecompat-wic.c: beside winecompat.c, in an object of its own so that only the modules that call
 * these routines take the imports they need (build/make-winelib.sh compiles every winecompat*.c).
 */

/*
 * The Windows Imaging Component (windowscodecs.dll, Windows Vista; an update for XP SP2), by which
 * Wine's oleaut32 decodes the pictures that are not bitmaps, icons or metafiles (GIF, JPEG, PNG).
 * It is not on the system: no factory, and OleLoadPicture of such a picture fails with this error
 * (E_NOTIMPL). GAPS.md.
 */

long __stdcall WICCreateImagingFactory_Proxy(unsigned int version, void **factory)
{
    if (factory != 0) *factory = 0;
    return 0x80004001L;
}

long __stdcall WICConvertBitmapSource(const void *format, void *source, void **converted)
{
    if (converted != 0) *converted = 0;
    return 0x80004001L;
}

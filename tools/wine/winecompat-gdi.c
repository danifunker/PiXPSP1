/*
 * winecompat-gdi.c: beside winecompat.c, in an object of its own so that only the modules that call
 * these routines take the imports they need (build/make-winelib.sh compiles every winecompat*.c).
 */

/*
 * GdiGetCharDimensions (an export of Wine's gdi32, GetCharDimensions of user32 on Windows): the
 * average width of a character of the font of a DC, as dialogs measure it (the extent of the 52
 * letters, halved and rounded, by 26), and the height of the font.
 */

typedef struct { long cx, cy; } WC_SIZE;
typedef struct { long tmHeight; long rest[14]; } WC_TEXTMETRIC;   /* larger than TEXTMETRICW */

__declspec(dllimport) int __stdcall GetTextMetricsW(void *dc, void *metrics);
__declspec(dllimport) int __stdcall GetTextExtentPointW(void *dc, const unsigned short *str, int count, WC_SIZE *size);

long __stdcall GdiGetCharDimensions(void *dc, void *metrics, long *height)
{
    static const unsigned short alphabet[] = {
        'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o','p','q','r','s','t','u','v','w','x','y','z',
        'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O','P','Q','R','S','T','U','V','W','X','Y','Z' };
    WC_TEXTMETRIC tm;
    WC_SIZE size;

    if (metrics != 0) {
        if (!GetTextMetricsW(dc, metrics)) return 0;
        tm.tmHeight = *(long *)metrics;
    } else if (!GetTextMetricsW(dc, &tm)) {
        return 0;
    }

    if (!GetTextExtentPointW(dc, alphabet, 52, &size)) return 0;
    if (height != 0) *height = tm.tmHeight;
    return (size.cx / 26 + 1) / 2;
}
void *__imp_GdiGetCharDimensions = (void *)GdiGetCharDimensions;

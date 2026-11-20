/*
 * A test of the C run-time bridge (xpcrt.lib): each check prints a line and the whole is also
 * written to the file named on the command line (ctest.txt by default), so that the result can
 * be read off the disk of a machine without a console to copy from.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <wchar.h>

static FILE *out;
static int failed;

static void check(const char *what, int ok)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (out) fprintf(out, "%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) failed++;
}

int main(int argc, char **argv)
{
    char buf[128], tiny[8], *end, *ctx, *tok;
    wchar_t wbuf[64];
    int a = 0, b = 0, n;
    long long big;
    double d;
    time_t t;
    struct tm *tm, tms;
    struct stat st;
    FILE *f;
    const char *name = argc > 1 ? argv[1] : "ctest.txt";

    out = fopen(name, "w");
    check("fopen for writing", out != NULL);

    n = sprintf(buf, "%d %s %5.2f %x", 42, "str", 3.14159, 255);
    check("sprintf", n == 15 && strcmp(buf, "42 str  3.14 ff") == 0);
    n = snprintf(tiny, sizeof tiny, "%s", "0123456789");
    check("snprintf truncates, returns the whole length", n == 10 && strcmp(tiny, "0123456") == 0);
    n = _snprintf(tiny, sizeof tiny, "%s", "0123456789");
    check("_snprintf returns -1 on overflow", n == -1 && memcmp(tiny, "01234567", 8) == 0);
    n = snprintf(NULL, 0, "%d-%d", 100, 200);
    check("snprintf(NULL, 0) counts", n == 7);
    n = sprintf_s(buf, sizeof buf, "%lld %llu %zu %hhd", -5000000000LL, 18446744073709551615ULL, (size_t)77, (char)5);
    check("sprintf_s with ll, z and hh", strcmp(buf, "-5000000000 18446744073709551615 77 5") == 0);
    n = swprintf(wbuf, 64, L"%ls-%d-%hs", L"wide", 7, "narrow");
    check("swprintf", n == 13 && wcscmp(wbuf, L"wide-7-narrow") == 0);

    n = sscanf("12 34 word", "%d %d %7s", &a, &b, tiny);
    check("sscanf", n == 3 && a == 12 && b == 34 && strcmp(tiny, "word") == 0);
    n = sscanf("9000000000", "%lld", &big);
    check("sscanf with ll", n == 1 && big == 9000000000LL);

    check("strtoll", strtoll("-123456789012", &end, 10) == -123456789012LL && *end == 0);
    check("strtoull hex", strtoull("0xFFFFFFFFFF", NULL, 0) == 0xFFFFFFFFFFULL);
    check("atoll", atoll("  77777777777") == 77777777777LL);

    check("strcpy_s", strcpy_s(buf, sizeof buf, "copy") == 0 && strcmp(buf, "copy") == 0);
    check("strcat_s", strcat_s(buf, sizeof buf, "+cat") == 0 && strcmp(buf, "copy+cat") == 0);
    check("strcpy_s too tiny", strcpy_s(tiny, 4, "too long") == ERANGE && tiny[0] == 0);
    check("strncpy_s _TRUNCATE", strncpy_s(tiny, sizeof tiny, "0123456789", _TRUNCATE) == STRUNCATE && strcmp(tiny, "0123456") == 0);
    strcpy(buf, "a,b;c");
    tok = strtok_s(buf, ",;", &ctx);
    check("strtok_s first", tok && strcmp(tok, "a") == 0);
    tok = strtok_s(NULL, ",;", &ctx); tok = strtok_s(NULL, ",;", &ctx);
    check("strtok_s third", tok && strcmp(tok, "c") == 0 && strtok_s(NULL, ",;", &ctx) == NULL);
    check("_itoa_s", _itoa_s(-255, buf, sizeof buf, 16) == 0 && strcmp(buf, "ffffff01") == 0);

    t = time(NULL);
    tm = localtime(&t);
    check("time and localtime", t > 1700000000 && tm != NULL && tm->tm_year >= 124);
    check("localtime_s", localtime_s(&tms, &t) == 0 && tms.tm_year == tm->tm_year);
    check("mktime round trip", mktime(&tms) == t);
    check("strftime", strftime(buf, sizeof buf, "%Y", &tms) == 4);

    d = sqrt(2.0);
    check("sqrt", d > 1.41421 && d < 1.41422);
    check("isnan, isinf", !isnan(d) && isnan(sqrt(-1.0)) && isinf(HUGE_VAL) && !isinf(d));
    check("round, trunc", round(2.5) == 3.0 && round(-2.5) == -3.0 && trunc(-2.7) == -2.0);
    check("float math", fabsf(sinf(0.5f) - 0.4794255f) < 1e-5f && floorf(2.7f) == 2.0f);

    /* (a second file, written and closed: the size of a file still open is not in its directory yet) */
    sprintf_s(buf, sizeof buf, "%s.tmp", name);
    f = fopen(buf, "wb");
    if (f) { fputs("0123456789", f); fclose(f); }
    check("stat", stat(buf, &st) == 0 && (st.st_mode & S_IFREG) && st.st_size == 10 && st.st_mtime > 1700000000);
    f = fopen(buf, "rb");
    check("fseeki64, ftelli64", f != NULL && _fseeki64(f, 3, SEEK_SET) == 0 && _ftelli64(f) == 3 && fgetc(f) == '3' &&
          _fseeki64(f, -2, SEEK_END) == 0 && fgetc(f) == '8' && _ftelli64(f) == 9);
    if (f) fclose(f);
    remove(buf);
    check("fopen_s of a missing file", fopen_s(&f, "c:\\no\\such\\file", "r") != 0 && f == NULL);

    {
        char *p = malloc(1000), big2[300];
        memset(big2, 'x', sizeof big2); big2[299] = 0;      /* (a buffer on the stack: a function with a cookie) */
        check("malloc, realloc", p != NULL && (p = realloc(p, 5000)) != NULL && strlen(big2) == 299);
        free(p);
    }

    fprintf(stderr, "%d failed\n", failed);
    if (out) { fprintf(out, "%d failed\n", failed); fclose(out); }
    return failed;
}

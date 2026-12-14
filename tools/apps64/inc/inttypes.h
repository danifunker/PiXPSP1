/* inttypes.h of the ARM64 kit (tools/apps64): the format macros of C99, as msvcrt.dll of XP prints them (I64) */
#ifndef _A64_INTTYPES_H
#define _A64_INTTYPES_H
#include <stdint.h>
#define PRId8 "d"
#define PRId16 "d"
#define PRId32 "d"
#define PRId64 "I64d"
#define PRIi8 "i"
#define PRIi16 "i"
#define PRIi32 "i"
#define PRIi64 "I64i"
#define PRIu8 "u"
#define PRIu16 "u"
#define PRIu32 "u"
#define PRIu64 "I64u"
#define PRIx8 "x"
#define PRIx16 "x"
#define PRIx32 "x"
#define PRIx64 "I64x"
#define PRIX8 "X"
#define PRIX16 "X"
#define PRIX32 "X"
#define PRIX64 "I64X"
#define PRIo32 "o"
#define PRIo64 "I64o"
#define PRIdMAX PRId64
#define PRIuMAX PRIu64
#define PRIxMAX PRIx64
#define PRIdPTR PRId64
#define PRIuPTR PRIu64
#define PRIxPTR PRIx64
#define PRIXPTR PRIX64
#define SCNd32 "d"
#define SCNd64 "I64d"
#define SCNu32 "u"
#define SCNu64 "I64u"
#define SCNx32 "x"
#define SCNx64 "I64x"
#define strtoimax _strtoi64
#define strtoumax _strtoui64
#endif

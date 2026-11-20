/*
 * The functions of msvcrt.dll this library uses, each under a name of its own (msvcrt.def imports
 * xpi_NAME as NAME): a program compiled with the headers of today defines some of these names
 * itself, as inline functions (sscanf, _vsnprintf), and the import of the same name would be a
 * second definition at link time.
 */
#define abort xpi_abort
#define asctime xpi_asctime
#define ceil xpi_ceil
#define _copysign xpi__copysign
#define ctime xpi_ctime
#define fflush xpi_fflush
#define _fileno xpi__fileno
#define floor xpi_floor
#define fopen xpi_fopen
#define free xpi_free
#define freopen xpi_freopen
#define fscanf xpi_fscanf
#define _fstat xpi__fstat
#define _fstati64 xpi__fstati64
#define _ftime xpi__ftime
#define fwscanf xpi_fwscanf
#define getenv xpi_getenv
#define gmtime xpi_gmtime
#define _i64toa xpi__i64toa
#define _iob xpi__iob
#define _itoa xpi__itoa
#define localtime xpi_localtime
#define log xpi_log
#define _lseeki64 xpi__lseeki64
#define _ltoa xpi__ltoa
#define _makepath xpi__makepath
#define malloc xpi_malloc
#define mktime xpi_mktime
#define pow xpi_pow
#define realloc xpi_realloc
#define _splitpath xpi__splitpath
#define sscanf xpi_sscanf
#define _stat xpi__stat
#define _stati64 xpi__stati64
#define strerror xpi_strerror
#define swscanf xpi_swscanf
#define time xpi_time
#define _ui64toa xpi__ui64toa
#define _ultoa xpi__ultoa
#define vfprintf xpi_vfprintf
#define vfwprintf xpi_vfwprintf
#define _vsnprintf xpi__vsnprintf
#define _vsnwprintf xpi__vsnwprintf
#define _wfopen xpi__wfopen
#define _wstat xpi__wstat
#define _wstati64 xpi__wstati64
#define strftime xpi_strftime
#define wcsftime xpi_wcsftime
#define strtod xpi_strtod
#define _pctype xpi__pctype

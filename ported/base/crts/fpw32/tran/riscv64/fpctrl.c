/*++

Module Name:

    fpctrl.c

Abstract:

    The floating point control and status of RISC-V for the run-time's math
    (tran\arm64\fpctrl.asm), and the rounding and the infinity beside it. The
    C code above works on one word laid out as the FPSCR of 32-bit ARM. Here
    it is made from fcsr, whose flags are in the opposite order and whose
    rounding modes have other numbers.

    RISC-V has no traps on floating point exceptions and no flush to zero:
    the enable bits read as zero, whatever was written.

--*/

#define FPSCR_ROUND_SHIFT 22
#define FPSCR_ENABLES     0x1f00                // the IEEE exception trap enables

//
// FPSCR: nearest, up, down, zero. fcsr: nearest, zero, down, up, and nearest
// with ties away from zero, which FPSCR has not.
//

static const unsigned char RoundToFcsr[4] = { 0, 3, 2, 1 };
static const unsigned char RoundFromFcsr[8] = { 0, 3, 2, 1, 0, 0, 0, 0 };

#if defined(CRTDLL) && defined(_NTSDK)
#define HUGE_NAME _HUGE_dll
#else
#define HUGE_NAME _HUGE
#endif

const union { unsigned __int64 Bits; double Value; } HUGE_NAME = { 0x7ff0000000000000 };

static __inline unsigned int
ReadFcsr (void)
{
    unsigned int Value;

    __asm__ __volatile__ ("frcsr %0" : "=r" (Value));
    return Value;
}

static __inline void
WriteFcsr (unsigned int Value)
{
    __asm__ __volatile__ ("fscsr %0" : : "r" (Value));
}

//
// Invalid, divide by zero, overflow, underflow, inexact: bits 0 to 4 of the
// FPSCR, 4 to 0 of fcsr. The same reversal both ways.
//

static unsigned int
ReverseFlags (unsigned int Flags)
{
    return ((Flags & 0x01) << 4) | ((Flags & 0x02) << 2) | (Flags & 0x04) |
           ((Flags & 0x08) >> 2) | ((Flags & 0x10) >> 4);
}

static unsigned int
FromFcsr (unsigned int Value)
{
    return ReverseFlags(Value) | ((unsigned int)RoundFromFcsr[(Value >> 5) & 7] << FPSCR_ROUND_SHIFT);
}

static unsigned int
ToFcsr (unsigned int Word)
{
    return ReverseFlags(Word) | ((unsigned int)RoundToFcsr[(Word >> FPSCR_ROUND_SHIFT) & 3] << 5);
}

unsigned int
_get_fpscr (void)
{
    return FromFcsr(ReadFcsr());
}

void
_set_fpscr (unsigned int Word)
{
    WriteFcsr(ToFcsr(Word));
}

//
// Sets the internal control word (masks, not enables) where the mask says and
// returns the old one.
//

unsigned int
_ctrlfp (unsigned int New, unsigned int Mask)
{
    unsigned int Fcsr = ReadFcsr();
    unsigned int Old = (FromFcsr(Fcsr & ~0x1f)) ^ FPSCR_ENABLES;

    WriteFcsr((Fcsr & 0x1f) | (ToFcsr((Old & ~Mask) | (New & Mask)) & ~0x1f));
    return Old;
}

unsigned int
_statfp (void)
{
    return ReverseFlags(ReadFcsr());
}

unsigned int
_clrfp (void)
{
    unsigned int Fcsr = ReadFcsr();

    WriteFcsr(Fcsr & ~0x1f);
    return ReverseFlags(Fcsr);
}

//
// The default control: round to nearest. The flags stay.
//

void
_FPreset (void)
{
    WriteFcsr(ReadFcsr() & 0x1f);
}

void
_set_statfp (unsigned int Flags)
{
    WriteFcsr(ReadFcsr() | ReverseFlags(Flags));
}

//
// x rounded to an integral value in the current rounding mode. From 2^52 on
// every value is integral; infinities and NaNs come back as they are.
//

double
_frnd (double x)
{
    double Magnitude;
    double Result;
    __int64 Integer;

    __asm__ ("fabs.d %0, %1" : "=f" (Magnitude) : "f" (x));
    if (!(Magnitude < 4503599627370496.0)) {
        return x;
    }

    __asm__ __volatile__ ("fcvt.l.d %0, %1, dyn" : "=r" (Integer) : "f" (x));
    __asm__ ("fcvt.d.l %0, %1\n\tfsgnj.d %0, %0, %2" : "=&f" (Result) : "r" (Integer), "f" (x));
    return Result;
}

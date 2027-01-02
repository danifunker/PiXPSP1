/* The test of ported/base/crts/fpw32/tran/riscv64/fpctrl.c (run.sh). Ends with the number of the check that failed. */
unsigned int _get_fpscr(void), _ctrlfp(unsigned int, unsigned int), _statfp(void), _clrfp(void);
void _set_fpscr(unsigned int), _FPreset(void), _set_statfp(unsigned int);
double _frnd(double);
extern const double _HUGE;
#define NEAR 0u
#define UP   (1u << 22)
#define DOWN (2u << 22)
#define ZERO (3u << 22)
#define MASKS 0x1f00
static unsigned int fcsr(void) { unsigned int v; __asm__ volatile("frcsr %0" : "=r"(v)); return v; }
static unsigned long bits(double d) { union { double d; unsigned long u; } x; x.d = d; return x.u; }
#define IS(a, b) (bits(a) == bits(b))
#define CHECK(c) do { n++; if (!(c)) return n; } while (0)
static volatile double zero = 0, one = 1, three = 3, big = 1e300, tiny = 1e-300;
int main(void)
{
    int n = 0; volatile double r; double nan;
    _set_fpscr(0); CHECK(fcsr() == 0 && _get_fpscr() == 0);
    /* rounding modes by their fcsr numbers, and back */
    _set_fpscr(UP); CHECK(fcsr() == 3 << 5); CHECK(_get_fpscr() == UP);
    CHECK(IS(_frnd(1.25), 2.0) && IS(_frnd(-1.75), -1.0)); _clrfp();
    _set_fpscr(DOWN); CHECK(fcsr() == 2 << 5); CHECK(_get_fpscr() == DOWN);
    CHECK(IS(_frnd(1.75), 1.0) && IS(_frnd(-1.25), -2.0)); _clrfp();
    _set_fpscr(ZERO); CHECK(fcsr() == 1 << 5); CHECK(_get_fpscr() == ZERO);
    CHECK(IS(_frnd(1.75), 1.0) && IS(_frnd(-1.75), -1.0)); _clrfp();
    /* the control word: masks set where no trap is enabled; only the bits of the mask change; the old one comes back */
    _set_fpscr(NEAR); CHECK(_ctrlfp(UP, 3u << 22) == MASKS); CHECK(_get_fpscr() == UP);
    CHECK(_ctrlfp(0, 0) == (UP | MASKS)); CHECK(_get_fpscr() == UP);
    CHECK(_ctrlfp(0, MASKS) == (UP | MASKS)); CHECK(_ctrlfp(NEAR, ~0u) == (UP | MASKS)); CHECK(fcsr() == 0);
    CHECK(IS(_frnd(0.5), 0.0) && IS(_frnd(1.5), 2.0) && IS(_frnd(2.5), 2.0) && IS(_frnd(-0.4), -0.0)); _clrfp();
    /* each flag, raised by the processor, as the bit of the FPSCR */
    r = zero / zero; CHECK(_statfp() == 1); CHECK(_clrfp() == 1); CHECK(_statfp() == 0);
    r = one / zero; CHECK(_clrfp() == 2);
    r = big * big; CHECK(_clrfp() == (4 | 16));
    r = tiny * tiny; CHECK(_clrfp() == (8 | 16));
    r = one / three; CHECK(_clrfp() == 16);
    _set_statfp(1 | 8); CHECK(fcsr() == (16 | 2)); CHECK(_statfp() == 9);
    _ctrlfp(DOWN, 3u << 22); CHECK(_statfp() == 9); _FPreset(); CHECK(_get_fpscr() == 9); _clrfp();
    /* what is integral or no number stays */
    CHECK(IS(_frnd(4503599627370497.0), 4503599627370497.0) && IS(_frnd(-1e300), -1e300) && IS(_frnd(4503599627370495.5), 4503599627370496.0));
    CHECK(bits(_HUGE) == 0x7ff0000000000000ul && IS(_frnd(_HUGE), _HUGE) && IS(_frnd(-_HUGE), -_HUGE));
    nan = zero / zero; CHECK(_frnd(nan) != _frnd(nan)); (void)r;
    return 0;
}

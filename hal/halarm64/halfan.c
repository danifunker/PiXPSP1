/*++

Module Name:

    halfan.c

Abstract:

    The fan of a Raspberry Pi 5, by the temperature of the chip, as Linux
    runs it from the board's device tree (pwm-fan on the second PWM of the
    RP1, channel 3, GPIO 45, polarity inverted, a period of 41566 ns; the
    thermal zone's trips at 50, 60, 67.5 and 75 degrees with 5 degrees of
    hysteresis, the levels 75, 125, 175 and 250 of 255, off below the first).

    The firmware leaves the fan full on (the pin a GPIO driven low), which is
    what there is until this starts and whenever this cannot work. Here: the
    clock of the PWM (the RP1's clock manager: from the 50 MHz crystal,
    divided by one), the channel, the pin given to the PWM, and a timer that
    reads the temperature every two seconds (the AVS monitor of the BCM2712,
    as Linux's bcm2711_thermal reads it: 450 degrees less 0.55 a count) and
    sets the level. From 75 degrees the pin is taken back and driven low,
    full on without the PWM: the way the firmware does it, seen to turn the
    fan on the user's board (2026-12-22), should the PWM not drive it.

    The registers and their values are those of Linux's clk-rp1.c, pwm-rp1.c
    and pinctrl-rp1.c. None of the PWM part has run on a board.

--*/

#include "halp.h"

#define PI5_RP1                 0x1F00000000UI64
#define PI5_AVS_TEMPERATURE     0x107D542200UI64

#define RP1_CLOCKS              0x018000
#define RP1_PWM1                0x09C000
#define RP1_IO_BANK2            0x0D8000
#define RP1_RIO2                0x0E8000
#define RP1_BLOCK_SIZE          0x4000

#define CLK_PWM1_CTRL           0x84
#define CLK_PWM1_DIV_INT        0x88
#define CLK_PWM1_DIV_FRAC       0x8C
#define CLK_CTRL_ENABLE         0x00000800
#define CLK_CTRL_AUXSRC_XOSC    (2 << 5)

#define PWM_GLOBAL_CTRL         0x00
#define PWM_CHANNEL             3
#define PWM_CHANNEL_CTRL        (0x14 + PWM_CHANNEL * 16)
#define PWM_RANGE               (0x18 + PWM_CHANNEL * 16)
#define PWM_DUTY                (0x20 + PWM_CHANNEL * 16)
#define PWM_CHANNEL_DEFAULT     0x00000101
#define PWM_POLARITY            0x00000008
#define PWM_SET_UPDATE          0x80000000
#define PWM_PERIOD              2078            // 41566 ns of a 50 MHz clock

#define FAN_PIN                 11              // GPIO 45 in bank 2
#define FAN_CONTROL             (FAN_PIN * 8 + 4)
#define FUNCSEL_MASK            0x1F
#define FUNCSEL_PWM1            0
#define FUNCSEL_RIO             5
#define RIO_OUT                 0x0
#define RIO_OE                  0x4
#define RIO_SET                 0x2000
#define RIO_CLEAR               0x3000

#define AVS_VALID               0x00010400
#define AVS_DATA                0x000003FF

#define FAN_INTERVAL_MS         2000
#define FAN_HYSTERESIS          5000
#define FAN_FULL_ON             75000

//
// The trips (thousandths of a degree) and their levels of 255.
//

static const struct {
    LONG Temperature;
    ULONG Level;
} HalpFanTrip[] = {
    {50000, 75},
    {60000, 125},
    {67500, 175},
    {75000, 250}
};

#define FAN_TRIPS (sizeof(HalpFanTrip) / sizeof(HalpFanTrip[0]))

static PUCHAR HalpFanClocks;
static PUCHAR HalpFanPwm;
static PUCHAR HalpFanBank;
static PUCHAR HalpFanRio;
static PUCHAR HalpFanTemperature;
static KTIMER HalpFanTimer;
static KDPC HalpFanDpc;
static ULONG HalpFanState;             // 0 off, 1 to FAN_TRIPS a level, FAN_TRIPS + 1 full on by the pin
ULONG HalpFanLastTemperature;

#define FAN_READ(Base, Offset)         READ_REGISTER_ULONG((PULONG)((Base) + (Offset)))
#define FAN_WRITE(Base, Offset, Value) WRITE_REGISTER_ULONG((PULONG)((Base) + (Offset)), (Value))

static VOID
HalpFanSet (
    IN ULONG State
    )
{
    ULONG Control = FAN_READ(HalpFanBank, FAN_CONTROL) & ~FUNCSEL_MASK;
    ULONG Level;

    if (State > FAN_TRIPS) {

        //
        // Full on by the pin: an output driven low.
        //

        FAN_WRITE(HalpFanRio, RIO_CLEAR + RIO_OUT, 1 << FAN_PIN);
        FAN_WRITE(HalpFanRio, RIO_SET + RIO_OE, 1 << FAN_PIN);
        FAN_WRITE(HalpFanBank, FAN_CONTROL, Control | FUNCSEL_RIO);
    } else {

        //
        // The level, of the period; the polarity is inverted, so this is
        // the part of the period the pin is low, and 0 leaves it high: off.
        //

        Level = State == 0 ? 0 : HalpFanTrip[State - 1].Level;
        FAN_WRITE(HalpFanPwm, PWM_DUTY, PWM_PERIOD * Level / 255);
        FAN_WRITE(HalpFanPwm, PWM_RANGE, PWM_PERIOD);
        FAN_WRITE(HalpFanPwm, PWM_CHANNEL_CTRL, PWM_CHANNEL_DEFAULT | PWM_POLARITY);
        FAN_WRITE(HalpFanPwm, PWM_GLOBAL_CTRL,
                  FAN_READ(HalpFanPwm, PWM_GLOBAL_CTRL) | (1 << PWM_CHANNEL) | PWM_SET_UPDATE);
        FAN_WRITE(HalpFanBank, FAN_CONTROL, Control | FUNCSEL_PWM1);
    }

    HalpFanState = State;
}

static VOID
HalpFanDeferred (
    IN PKDPC Dpc,
    IN PVOID Context,
    IN PVOID SystemArgument1,
    IN PVOID SystemArgument2
    )
{
    ULONG Status = FAN_READ(HalpFanTemperature, 0);
    ULONG State = HalpFanState;
    LONG Temperature;

    UNREFERENCED_PARAMETER(Dpc);
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(SystemArgument1);
    UNREFERENCED_PARAMETER(SystemArgument2);

    //
    // No reading: full on, the safe side.
    //

    if ((Status & AVS_VALID) == 0) {
        if (State != FAN_TRIPS + 1) {
            HalpFanSet(FAN_TRIPS + 1);
        }

        return;
    }

    Temperature = 450000 - 550 * (LONG)(Status & AVS_DATA);
    HalpFanLastTemperature = (ULONG)Temperature;

    //
    // Up at a trip, down 5 degrees below it; full on by the pin from 75
    // degrees (the last trip), until the chip is 5 degrees under it.
    //

    if (Temperature >= FAN_FULL_ON) {
        State = FAN_TRIPS + 1;
    } else {
        if (State > FAN_TRIPS) {
            State = FAN_TRIPS;
        }

        while (State < FAN_TRIPS && Temperature >= HalpFanTrip[State].Temperature) {
            State += 1;
        }

        while (State > 0 && Temperature < HalpFanTrip[State - 1].Temperature - FAN_HYSTERESIS) {
            State -= 1;
        }

        if (HalpFanState > FAN_TRIPS && Temperature >= HalpFanTrip[FAN_TRIPS - 1].Temperature - FAN_HYSTERESIS) {
            State = FAN_TRIPS + 1;
        }
    }

    if (State != HalpFanState) {
        HalpFanSet(State);
    }
}

VOID
HalpFanInitialize (
    VOID
    )

/*++

Routine Description:

    Starts the control of the fan on a Raspberry Pi 5: maps what it uses,
    turns the clock of the PWM on and sets the level of the temperature now,
    then looks every two seconds. Called once the executive is up. If
    anything cannot be mapped the fan stays as the firmware left it, on.

--*/

{
    PHYSICAL_ADDRESS Address;
    LARGE_INTEGER Due;

    Address.QuadPart = PI5_RP1 + RP1_CLOCKS;
    HalpFanClocks = MmMapIoSpace(Address, RP1_BLOCK_SIZE, MmNonCached);
    Address.QuadPart = PI5_RP1 + RP1_PWM1;
    HalpFanPwm = MmMapIoSpace(Address, RP1_BLOCK_SIZE, MmNonCached);
    Address.QuadPart = PI5_RP1 + RP1_IO_BANK2;
    HalpFanBank = MmMapIoSpace(Address, RP1_BLOCK_SIZE, MmNonCached);
    Address.QuadPart = PI5_RP1 + RP1_RIO2;
    HalpFanRio = MmMapIoSpace(Address, RP1_BLOCK_SIZE, MmNonCached);
    Address.QuadPart = PI5_AVS_TEMPERATURE;
    HalpFanTemperature = MmMapIoSpace(Address, sizeof(ULONG), MmNonCached);
    if ((HalpFanClocks == NULL) || (HalpFanPwm == NULL) || (HalpFanBank == NULL) || (HalpFanRio == NULL) ||
        (HalpFanTemperature == NULL)) {
        HalpSerialOutput("Pi 5 HAL: fan control not started, the fan stays on\n");
        return;
    }

    //
    // An RP1 that does not answer (its clock manager reads as zero where the
    // system clock's control is): nothing is touched.
    //

    FAN_WRITE(HalpFanClocks, CLK_PWM1_DIV_INT, 1);
    FAN_WRITE(HalpFanClocks, CLK_PWM1_DIV_FRAC, 0);
    FAN_WRITE(HalpFanClocks, CLK_PWM1_CTRL, CLK_CTRL_AUXSRC_XOSC);
    FAN_WRITE(HalpFanClocks, CLK_PWM1_CTRL, CLK_CTRL_AUXSRC_XOSC | CLK_CTRL_ENABLE);

    HalpFanState = FAN_TRIPS + 1;
    KeInitializeDpc(&HalpFanDpc, HalpFanDeferred, NULL);
    KeInitializeTimerEx(&HalpFanTimer, NotificationTimer);
    Due.QuadPart = -10000 * (LONGLONG)FAN_INTERVAL_MS;
    KeSetTimerEx(&HalpFanTimer, Due, FAN_INTERVAL_MS, &HalpFanDpc);
    HalpSerialOutput("Pi 5 HAL: fan by temperature (50, 60, 67.5, 75 degrees)\n");
}

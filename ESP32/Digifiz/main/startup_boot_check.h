#ifndef STARTUP_BOOT_CHECK_H
#define STARTUP_BOOT_CHECK_H

#include <stdbool.h>
#include <stdint.h>

#define STARTUP_BOOT_CHECK_MS 2000u
/* Fixed visible test level, independent of automatic dimming/themes/effects. */
#define STARTUP_BOOT_CHECK_LED_LEVEL 64u

#ifdef DIGIFIZ_REFIZ_DISPLAY
#define STARTUP_BOOT_CHECK_DEFAULT 1
#else
#define STARTUP_BOOT_CHECK_DEFAULT 0
#endif

#if defined(DIGIFIZ_NEXT_DISPLAY) || defined(DIGIFIZ_REFIZ_DISPLAY)
#define STARTUP_BOOT_CHECK_PARAMS(PARAM) \
    PARAM(U8, startupBootCheck, \
        .p_name = "startup boot check", \
        .p_info = "Show speed 255 and all other segments for 2 seconds on boot", \
        .value = STARTUP_BOOT_CHECK_DEFAULT, .max = 1,)
#else
#define STARTUP_BOOT_CHECK_PARAMS(PARAM)
#endif

/* Physical LED order: speed occupies bits 227..268 (two sets of 3 digits).
 * Every other segment/backlight stays on, including disabled RPM scale marks. */
static inline bool startup_boot_check_next_led(unsigned led, uint8_t digit2, uint8_t digit5)
{
    if (led >= 227 && led < 269) {
        unsigned digit = (led - 227) / 7;
        uint8_t glyph = digit % 3 == 0 ? digit2 : digit5;
        return (glyph & (1u << ((led - 227) % 7))) != 0;
    }
    return true;
}

#endif

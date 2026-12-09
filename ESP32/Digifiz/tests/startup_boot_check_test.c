#include "startup_boot_check.h"
#include "refiz_payload.h"
#include "xparam.h"
#include <assert.h>
#include <stdio.h>

typedef struct {
    STARTUP_BOOT_CHECK_PARAMS(DECLARE_PARAM)
    uint8_t sentinel;
} boot_params_t;
static const boot_params_t defaults = {STARTUP_BOOT_CHECK_PARAMS(DEFINE_PARAM)};

int main(void)
{
#if defined(DIGIFIZ_REFIZ_DISPLAY) || defined(DIGIFIZ_NEXT_DISPLAY)
    assert(defaults.startupBootCheck.min == 0 && defaults.startupBootCheck.max == 1);
#ifdef DIGIFIZ_REFIZ_DISPLAY
    assert(defaults.startupBootCheck.value == 1);
#else
    assert(defaults.startupBootCheck.value == 0);
#endif
#else
    assert(sizeof(defaults) == 1); /* No added NCA parameter. */
#endif

    /* Check every physical Next LED, including the normally hidden RPM marks. */
    const uint8_t expected[6] = {0x76, 0x6D, 0x6D, 0x76, 0x6D, 0x6D};
    for (unsigned led = 0; led < 303; ++led) {
        bool on = startup_boot_check_next_led(led, 0x76, 0x6D);
        if (led >= 227 && led < 269) {
            unsigned index = led - 227;
            assert(on == ((expected[index / 7] >> (index % 7)) & 1));
        } else {
            assert(on);
        }
    }

    uint8_t payload[REFIZ_PAYLOAD_BYTES];
    refiz_startup_boot_payload(payload);
    /* Original SLCD encodings for 255 turn off these five physical bits. */
    for (unsigned bit = 0; bit < REFIZ_NORMAL_BITS; ++bit) {
        bool expected_on = bit != 223 && bit != 251 && bit != 221 && bit != 247 && bit != 217;
        assert(((payload[bit / 8] >> (bit % 8)) & 1) == expected_on);
    }
    for (unsigned byte = REFIZ_NORMAL_BITS / 8; byte < REFIZ_PAYLOAD_BYTES; ++byte)
        assert(payload[byte] == refiz_default_payload[byte]);

    uint8_t frame[REFIZ_MAX_FRAME_BYTES];
    size_t size = refiz_build_payload_frame(frame, payload, true);
    assert(size == REFIZ_MAX_FRAME_BYTES);
    assert((frame[7] | frame[8] << 8) == REFIZ_PAYLOAD_BITS);
    assert(memcmp(frame + 9, payload, sizeof(payload)) == 0);
    uint8_t checksum = 0;
    for (unsigned i = 2; i < size; ++i) checksum ^= frame[i];
    assert(checksum == 0);
    puts("Startup defaults, Next segment pattern and ReFIZ full frame passed");
}

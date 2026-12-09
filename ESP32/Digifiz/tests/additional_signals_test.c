#include "additional_signals.h"
#include <assert.h>
#include <stdio.h>

static bool same_color(led_rgb_t a, led_rgb_t b)
{
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

int main(void)
{
    additional_signals_t defaults = readAdditionalSignals();
    assert(!defaults.abs_malfunction);
    assert(!defaults.check_engine);
    assert(!defaults.airbag_malfunction);

    for (unsigned faults = 0; faults < 8; ++faults) {
        additional_signals_t signals = {
            .abs_malfunction = (faults & 1) != 0,
            .check_engine = (faults & 2) != 0,
            .airbag_malfunction = (faults & 4) != 0,
        };
        additional_indicators_t indicators = additional_signal_indicators(signals);
        assert(indicators.mfa1 == signals.check_engine);
        assert(indicators.mfa2 == signals.airbag_malfunction);
    }

    led_rgb_t theme = {12, 34, 56};
    for (unsigned led = 0; led < 320; ++led) {
        led_rgb_t color = additional_signal_color(led, theme);
        if (led == 17) assert(same_color(color, (led_rgb_t){255, 255, 0}));
        else if (led == 16) assert(same_color(color, (led_rgb_t){255, 0, 0}));
        else assert(same_color(color, theme));
    }
    puts("Additional signal defaults, indicator mapping and colors passed");
    return 0;
}

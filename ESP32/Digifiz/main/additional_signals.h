#ifndef ADDITIONAL_SIGNALS_H
#define ADDITIONAL_SIGNALS_H

#include <stdbool.h>
#include "led_effects.h"

/* Configure/release Next GPIOs and invert IO44 onto IO43 (ABS) each display tick. */
void updateAdditionalSignals(bool enabled);

/* Binary faults: checkEng high = check engine, IO42 high = airbag, IO43 high = ABS. */
bool getAdditionalABSMalfunction(void);
bool getAdditionalCheckEngine(void);
bool getAdditionalAirbagMalfunction(void);

typedef struct {
    bool abs_malfunction;
    bool check_engine;
    bool airbag_malfunction;
} additional_signals_t;

additional_signals_t readAdditionalSignals(void);

typedef struct {
    bool mfa1;
    bool mfa2;
} additional_indicators_t;

static inline additional_indicators_t additional_signal_indicators(additional_signals_t signals)
{
    /* ABS is driven separately on IO43, outside the two MFA positions. */
    return (additional_indicators_t){signals.check_engine, signals.airbag_malfunction};
}

/* Physical LED offsets in DigifizNextDisplay (MFA2 precedes MFA1). */
static inline led_rgb_t additional_signal_color(unsigned led, led_rgb_t base)
{
    if (led == 17) return (led_rgb_t){255, 255, 0};  /* MFA1: yellow check engine */
    if (led == 16) return (led_rgb_t){255, 0, 0};    /* MFA2: red airbag */
    return base;
}

#endif

#include "additional_signals.h"

/* Inactive placeholders until the physical signal sources are implemented. */
bool getAdditionalABSMalfunction(void) { return false; }
bool getAdditionalCheckEngine(void) { return false; }
bool getAdditionalAirbagMalfunction(void) { return false; }

additional_signals_t readAdditionalSignals(void)
{
    return (additional_signals_t){
        .abs_malfunction = getAdditionalABSMalfunction(),
        .check_engine = getAdditionalCheckEngine(),
        .airbag_malfunction = getAdditionalAirbagMalfunction(),
    };
}

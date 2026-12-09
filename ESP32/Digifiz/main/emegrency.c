#include "emergency.h"
#include "params.h"
#include "display_next.h"
#include "reg_inout.h"
#include "esp_log.h"
#include "millis.h"

uint8_t emergency_state = 0;
uint16_t emergencyRPM = 3000;
uint8_t last_emergency_state = 0;

#define EMERGENCY_OIL03_LOW       0x01
#define EMERGENCY_OIL18_HIGH_RPM  0x02

static uint8_t oil18BlinkState = 0;

void initEmergencyModule()
{
    ESP_LOGI(LOG_TAG, "initEmergencyModule started");
}

uint8_t processCHECKEngine()
{
#ifdef DIGIFIZ_NEXT_DISPLAY
    if (digifiz_parameters.additionalSignals.value == 1)
    {
        /* In this mode the additional check-engine input drives MFA1 instead. */
        setCheckEngine(false);
        return 0;
    }
#endif
    //TODO implement
    if (digifiz_reg_in.checkEng==1)
    {
        setCheckEngine(false);
    }
    else
    {
        setCheckEngine(true);
    }
    return 0;
}

uint8_t processOilPressure(int mRPM)
{
    uint8_t state = 0;

    /*
     * oil03 == 0 means 0.3 bar sensor is active / low pressure.
     * This must always show solid oil indicator, but without buzzer by itself.
     */

    emergency_state = 0;
    const uint8_t oil03_input = digifiz_reg_in.oil03 ? 1 : 0;
    const uint8_t invert_oil03_input = digifiz_parameters.option_invert_oil03_input.value ? 1 : 0;
    if ((oil03_input ^ invert_oil03_input) == 0)
    {
        state |= EMERGENCY_OIL03_LOW;
    }

#if !defined(EMERGENCY_DISABLE_SENSOR_CHECK) && !defined(AUDI_DISPLAY) && !defined(AUDI_RED_DISPLAY)
    /*
     * By default oil18 == 1 means pressure is not enough.
     * Inversion supports sensors/wiring with the opposite polarity.
     */
    const uint8_t oil18_input = digifiz_reg_in.oil18 ? 1 : 0;
    const uint8_t invert_oil18_input = digifiz_parameters.option_invert_oil18_input.value ? 1 : 0;
    if (digifiz_parameters.option_enable_oil18_input.value &&
        (mRPM > emergencyRPM) && ((oil18_input ^ invert_oil18_input) == 1))
    {
        state |= EMERGENCY_OIL18_HIGH_RPM;
    }
#endif

    emergency_state = state;
    last_emergency_state = emergency_state;

    return emergency_state;
}

void checkEmergency(int mRPM)
{
  if (digifiz_parameters.option_testmode_on.value)
  {  
    // digifiz_reg_out.byte+=1;
    // digifiz_reg_out.byte = digifiz_reg_out.byte%8;
  }
  else
  {
    emergency_state = processOilPressure(mRPM);
    processCHECKEngine();

    uint8_t oilIndicatorOn = 0;
    uint8_t buzzerOnFlag = 0;

    /*
     * 0.3 bar low pressure:
     * solid oil indicator, no buzzer by itself.
     */
    if (emergency_state & EMERGENCY_OIL03_LOW)
    {
        oilIndicatorOn = 1;
    }

    /*
     * 1.8 bar missing at high RPM:
     * buzzer enabled.
     * Indicator blinks unless 0.3 bar is also low,
     * in which case indicator stays solid.
     */
    if (emergency_state & EMERGENCY_OIL18_HIGH_RPM)
    {
        buzzerOnFlag = 1;

        if (emergency_state & EMERGENCY_OIL03_LOW)
        {
            oilIndicatorOn = 1;      // full lit, not blinking
        }
        else
        {
            oil18BlinkState = !oil18BlinkState;
            oilIndicatorOn = oil18BlinkState;
        }
    }
    else
    {
        oil18BlinkState = 0;         // reset blink when fault disappears
    }

#ifdef USE_DISPLAY_LEDS
    digifiz_reg_out.led_p_oil = oilIndicatorOn;
#endif

#ifdef DIGIFIZ_LCD_DISPLAY
    setLCDOilIndicator(oilIndicatorOn);
#endif

#ifdef DIGIFIZ_NEXT_DISPLAY
    setOilIndicator(oilIndicatorOn);
#endif

#if defined(DIGIFIZ_REFIZ_DISPLAY) || defined(DIGIFIZ_NCA_DISPLAY)
    setOilIndicator(oilIndicatorOn);
#endif

    if (buzzerOnFlag)
    {
        buzzerOn();
    }
    else
    {
        buzzerOff();
    }
  }
}

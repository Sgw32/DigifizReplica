#include "additional_signals.h"
#include "setup.h"

#ifdef DIGIFIZ_NEXT_DISPLAY
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_err.h"
#include "reg_inout.h"

#define AIRBAG_GPIO GPIO_NUM_42
#define MIRROR_INPUT_GPIO GPIO_NUM_44
#define MIRROR_OUTPUT_GPIO GPIO_NUM_43

static bool gpio_active;
static bool abs_active;

void updateAdditionalSignals(bool enabled)
{
    if (enabled && !gpio_active) {
        /* Remove UART IO-mux routing before using the default console pins. */
        ESP_ERROR_CHECK(gpio_reset_pin(AIRBAG_GPIO));
        ESP_ERROR_CHECK(gpio_reset_pin(MIRROR_INPUT_GPIO));
        ESP_ERROR_CHECK(gpio_reset_pin(MIRROR_OUTPUT_GPIO));
        gpio_config_t input = {
            .pin_bit_mask = 1ULL << AIRBAG_GPIO,
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&input));
        input.pin_bit_mask = 1ULL << MIRROR_INPUT_GPIO;
        input.pull_up_en = GPIO_PULLUP_DISABLE;
        input.pull_down_en = GPIO_PULLDOWN_ENABLE;
        ESP_ERROR_CHECK(gpio_config(&input));
        ESP_ERROR_CHECK(gpio_set_level(MIRROR_OUTPUT_GPIO, 0));
        gpio_config_t output = {
            .pin_bit_mask = 1ULL << MIRROR_OUTPUT_GPIO,
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        ESP_ERROR_CHECK(gpio_config(&output));
        gpio_active = true;
    } else if (!enabled && gpio_active) {
        ESP_ERROR_CHECK(gpio_set_level(MIRROR_OUTPUT_GPIO, 0));
        ESP_ERROR_CHECK(gpio_reset_pin(MIRROR_OUTPUT_GPIO));
        ESP_ERROR_CHECK(gpio_reset_pin(MIRROR_INPUT_GPIO));
        ESP_ERROR_CHECK(gpio_reset_pin(AIRBAG_GPIO));
#ifdef CONFIG_ESP_CONSOLE_UART_DEFAULT
        ESP_ERROR_CHECK(uart_set_pin(UART_NUM_0, GPIO_NUM_43, GPIO_NUM_44,
                                     UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
#endif
        gpio_active = false;
        abs_active = false;
    }
    if (gpio_active) {
        abs_active = gpio_get_level(MIRROR_INPUT_GPIO) != 0;
        ESP_ERROR_CHECK(gpio_set_level(MIRROR_OUTPUT_GPIO, abs_active));
    }
}

bool getAdditionalABSMalfunction(void)
{
    return gpio_active && abs_active;
}

bool getAdditionalCheckEngine(void)
{
    return gpio_active && digifiz_reg_in.glheatInd == 0;
}

bool getAdditionalAirbagMalfunction(void)
{
    return gpio_active && gpio_get_level(AIRBAG_GPIO) == 0;
}
#else
void updateAdditionalSignals(bool enabled) { (void)enabled; }
bool getAdditionalABSMalfunction(void) { return false; }
bool getAdditionalCheckEngine(void) { return false; }
bool getAdditionalAirbagMalfunction(void) { return false; }
#endif

additional_signals_t readAdditionalSignals(void)
{
    return (additional_signals_t){
        .abs_malfunction = getAdditionalABSMalfunction(),
        .check_engine = getAdditionalCheckEngine(),
        .airbag_malfunction = getAdditionalAirbagMalfunction(),
    };
}

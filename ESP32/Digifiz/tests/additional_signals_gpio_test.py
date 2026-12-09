"""Compile the production signal module against fake ESP-IDF GPIO/UART APIs."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

PROJECT = Path(__file__).resolve().parents[1]


class AdditionalGPIOTests(unittest.TestCase):
    def test_gpio_sources_mirroring_and_mode_changes(self):
        with tempfile.TemporaryDirectory(prefix="digifiz-additional-gpio-") as temporary:
            root = Path(temporary)
            (root / "driver").mkdir()
            for name in ("additional_signals.c", "additional_signals.h", "led_effects.h"):
                shutil.copy2(PROJECT / "main" / name, root / name)
            (root / "setup.h").write_text(
                "#define DIGIFIZ_NEXT_DISPLAY\n#define CONFIG_ESP_CONSOLE_UART_DEFAULT\n")
            (root / "esp_err.h").write_text(
                "#include <assert.h>\n#define ESP_ERROR_CHECK(call) assert((call) == 0)\n")
            (root / "reg_inout.h").write_text(
                "struct inputs { unsigned short checkEng : 1; };\n"
                "extern struct inputs digifiz_reg_in;\n")
            (root / "driver/gpio.h").write_text("""
#include <stdint.h>
#define GPIO_NUM_42 42
#define GPIO_NUM_43 43
#define GPIO_NUM_44 44
#define GPIO_MODE_INPUT 1
#define GPIO_MODE_OUTPUT 2
#define GPIO_PULLUP_ENABLE 1
#define GPIO_PULLUP_DISABLE 0
#define GPIO_PULLDOWN_ENABLE 1
#define GPIO_PULLDOWN_DISABLE 0
#define GPIO_INTR_DISABLE 0
typedef struct {
    uint64_t pin_bit_mask;
    int mode, pull_up_en, pull_down_en, intr_type;
} gpio_config_t;
int gpio_reset_pin(int);
int gpio_config(const gpio_config_t *);
int gpio_set_level(int, int);
int gpio_get_level(int);
""")
            (root / "driver/uart.h").write_text("""
#define UART_NUM_0 0
#define UART_PIN_NO_CHANGE -1
int uart_set_pin(int, int, int, int, int);
""")
            (root / "test.c").write_text("""
#include <assert.h>
#include "additional_signals.h"
#include "driver/gpio.h"
#include "reg_inout.h"
struct inputs digifiz_reg_in;
static int levels[49], modes[49], config_calls, reset_calls, uart_calls;
int gpio_reset_pin(int pin) {
    assert(pin >= 42 && pin <= 44);
    modes[pin] = 0; ++reset_calls; return 0;
}
int gpio_config(const gpio_config_t *config) {
    int pin = config->pin_bit_mask == (1ULL << 42) ? 42 :
              config->pin_bit_mask == (1ULL << 43) ? 43 : 44;
    assert(config->pin_bit_mask == (1ULL << pin));
    assert(config->mode == (pin == 44 ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT));
    assert(config->pull_up_en == (pin == 42));
    assert(config->pull_down_en == (pin == 43));
    assert(config->intr_type == GPIO_INTR_DISABLE);
    modes[pin] = config->mode; ++config_calls; return 0;
}
int gpio_set_level(int pin, int level) {
    assert(pin == 44); assert(level == 0 || level == 1);
    levels[pin] = level; return 0;
}
int gpio_get_level(int pin) {
    assert(pin == 42 || pin == 43);
    assert(modes[pin] == GPIO_MODE_INPUT);
    return levels[pin];
}
int uart_set_pin(int uart, int tx, int rx, int rts, int cts) {
    assert(uart == 0 && tx == 43 && rx == 44 && rts == -1 && cts == -1);
    assert(levels[44] == 0); ++uart_calls; return 0;
}
int main(void) {
    updateAdditionalSignals(false);
    assert(config_calls == 0 && reset_calls == 0 && uart_calls == 0);
    assert(!getAdditionalCheckEngine() && !getAdditionalAirbagMalfunction());
    levels[42] = 1;
    updateAdditionalSignals(true);
    assert(config_calls == 3 && reset_calls == 3);
    for (unsigned bits = 0; bits < 8; ++bits) {
        levels[42] = (bits & 1) != 0;
        digifiz_reg_in.checkEng = (bits & 2) != 0;
        levels[43] = (bits & 4) != 0;
        updateAdditionalSignals(true);
        additional_signals_t signals = readAdditionalSignals();
        additional_indicators_t indicators = additional_signal_indicators(signals);
        assert(!signals.abs_malfunction);
        assert(indicators.mfa1 == !levels[42]);
        assert(indicators.mfa2 == digifiz_reg_in.checkEng);
        assert(levels[44] == levels[43]);
    }
    assert(config_calls == 3);  /* No repeated GPIO reconfiguration. */
    digifiz_reg_in.checkEng = 0;
    assert(!getAdditionalAirbagMalfunction());  /* No latched fault. */
    updateAdditionalSignals(false);
    assert(levels[44] == 0 && uart_calls == 1 && reset_calls == 6);
    assert(!getAdditionalCheckEngine() && !getAdditionalAirbagMalfunction());
    updateAdditionalSignals(false);
    assert(uart_calls == 1 && reset_calls == 6);
    updateAdditionalSignals(true);
    assert(config_calls == 6 && levels[44] == levels[43]);
}
""")
            self.compile_and_run(root, root / "test.c")
            # ReFIZ must neither configure these pins nor require GPIO/UART headers.
            (root / "setup.h").write_text("#define DIGIFIZ_REFIZ_DISPLAY\n")
            shutil.rmtree(root / "driver")
            self.compile_and_run(root, PROJECT / "tests/additional_signals_test.c")

    def compile_and_run(self, root, source):
        subprocess.run([
            "cc", "-std=c11", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined", "-I", str(root), str(source),
            str(root / "additional_signals.c"), "-o", str(root / "test"),
        ], check=True)
        subprocess.run([str(root / "test")], check=True)


if __name__ == "__main__":
    unittest.main()

"""Compile the production signal module against fake ESP-IDF GPIO/UART APIs."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

PROJECT = Path(__file__).resolve().parents[1]


def display_function(signature):
    source = (PROJECT / "main/display_next.c").read_text()
    start = source.index(signature)
    opening = source.index("{", start)
    depth, end = 1, opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end]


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
            # Use the Next register layout so the LSB-first dump samples exercise bit 4.
            registers = (PROJECT / "main/reg_inout.h").read_text()
            start = registers.index("typedef struct DigifizIn")
            end = registers.index("} DigifizIn;", start) + len("} DigifizIn;")
            (root / "reg_inout.h").write_text(
                "#include <stdint.h>\n" + registers[start:end] +
                "\nextern DigifizIn digifiz_reg_in;\n")
            # Execute the production display functions with only their hardware
            # state replaced, including the guard against MFA bank selection.
            (root / "display_indicator_functions.h").write_text(
                display_function("void setMFABlock(uint8_t block)") + "\n" +
                display_function("static void process_additional_indicators(void)"))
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
DigifizIn digifiz_reg_in;
struct { struct { unsigned value; } additionalSignals, option_testmode_on; } digifiz_parameters;
struct { bool mfa1_ind, mfa2_ind; } display;
struct { unsigned byte; bool led_mfa1, led_mfa2; } digifiz_reg_out;
#include "display_indicator_functions.h"
static int levels[49], modes[49], config_calls, reset_calls, uart_calls;
int gpio_reset_pin(int pin) {
    assert(pin >= 42 && pin <= 44);
    modes[pin] = 0; ++reset_calls; return 0;
}
int gpio_config(const gpio_config_t *config) {
    int pin = config->pin_bit_mask == (1ULL << 42) ? 42 :
              config->pin_bit_mask == (1ULL << 43) ? 43 : 44;
    assert(config->pin_bit_mask == (1ULL << pin));
    assert(config->mode == (pin == 43 ? GPIO_MODE_OUTPUT : GPIO_MODE_INPUT));
    assert(config->pull_up_en == 0);
    assert(config->pull_down_en == (pin != 43));
    assert(config->intr_type == GPIO_INTR_DISABLE);
    modes[pin] = config->mode; ++config_calls; return 0;
}
int gpio_set_level(int pin, int level) {
    assert(pin == 43); assert(level == 0 || level == 1);
    levels[pin] = level; return 0;
}
int gpio_get_level(int pin) {
    assert(pin == 42 || pin == 44);
    assert(modes[pin] == GPIO_MODE_INPUT);
    return levels[pin];
}
int uart_set_pin(int uart, int tx, int rx, int rts, int cts) {
    assert(uart == 0 && tx == 43 && rx == 44 && rts == -1 && cts == -1);
    assert(levels[43] == 0); ++uart_calls; return 0;
}
int main(void) {
    updateAdditionalSignals(false);
    assert(config_calls == 0 && reset_calls == 0 && uart_calls == 0);
    assert(!getAdditionalCheckEngine() && !getAdditionalAirbagMalfunction());
    levels[42] = 0;
    updateAdditionalSignals(true);
    assert(config_calls == 3 && reset_calls == 3);
    assert(!getAdditionalAirbagMalfunction());
    digifiz_parameters.additionalSignals.value = 1;
    digifiz_reg_in.bytes[1] = 0xff;
    digifiz_reg_in.bytes[0] = 0xfb;  /* 11011111 */
    assert(getAdditionalCheckEngine());
    digifiz_reg_in.bytes[0] = 0xeb;  /* 11010111 */
    assert(!getAdditionalCheckEngine());
    for (unsigned bits = 0; bits < 16; ++bits) {
        levels[42] = (bits & 1) != 0;
        digifiz_reg_in.glheatInd = (bits & 2) != 0;
        digifiz_reg_in.checkEng = (bits & 8) != 0;
        levels[44] = (bits & 4) != 0;
        updateAdditionalSignals(true);
        additional_signals_t signals = readAdditionalSignals();
        additional_indicators_t indicators = additional_signal_indicators(signals);
        assert(signals.abs_malfunction == levels[43]);
        assert(indicators.mfa1 == digifiz_reg_in.checkEng);
        assert(indicators.mfa2 == levels[42]);
        assert(levels[43] == !levels[44]);
        process_additional_indicators();
        assert(display.mfa1_ind == indicators.mfa1);
        assert(display.mfa2_ind == indicators.mfa2);
        assert(digifiz_reg_out.led_mfa1 == indicators.mfa1);
        assert(digifiz_reg_out.led_mfa2 == indicators.mfa2);
        setMFABlock(0);
        setMFABlock(1);
        assert(display.mfa1_ind == indicators.mfa1 && display.mfa2_ind == indicators.mfa2);
    }
    assert(config_calls == 3);  /* No repeated GPIO reconfiguration. */
    levels[42] = 0;
    assert(!getAdditionalAirbagMalfunction());  /* No latched fault. */
    updateAdditionalSignals(false);
    assert(levels[43] == 0 && uart_calls == 1 && reset_calls == 6);
    assert(!getAdditionalCheckEngine() && !getAdditionalAirbagMalfunction());
    assert(!getAdditionalABSMalfunction());
    digifiz_parameters.additionalSignals.value = 0;
    process_additional_indicators();
    setMFABlock(0);
    assert(!display.mfa1_ind && display.mfa2_ind);
    setMFABlock(1);
    assert(display.mfa1_ind && !display.mfa2_ind);
    updateAdditionalSignals(false);
    assert(uart_calls == 1 && reset_calls == 6);
    updateAdditionalSignals(true);
    assert(config_calls == 6 && levels[43] == !levels[44]);
}
""")
            self.compile_and_run(root, root / "test.c")
            # Other variants must not configure pins or require GPIO/UART headers.
            shutil.rmtree(root / "driver")
            for variant in ("DIGIFIZ_REFIZ_DISPLAY", "DIGIFIZ_NCA_DISPLAY"):
                (root / "setup.h").write_text(f"#define {variant}\n")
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

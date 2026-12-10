/* Digifiz Replica Next
*/
#include <stdio.h>
#include <esp_ota_ops.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h" // Include semaphore/mutex header

#include "digifiz_ws_server.h"
#include "ble_module.h"

#include "driver/gpio.h"
#include "driver/rtc_io.h"
#include "esp_log.h"
#include "esp_err.h"
#include "esp_attr.h"
#include "esp_sleep.h"
#include "esp_wifi.h"
#include <time.h>
#include "led_strip.h"
#include "sdkconfig.h"

#include "esp_adc/adc_oneshot.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"

#include "setup.h"
#include "params.h"
#include "additional_signals.h"
#include "startup_boot_check.h"
#include "display_next.h"
#include "tacho.h"
#include "adc.h"
#include "speedometer.h"
#include "speed_filter.h"
#ifdef DIGIFIZ_PARTITION_LAYOUT_8MB
#include "oscilloscope.h"
#endif
#include "device_sleep.h"
#include "reg_inout.h"
#include "buzzer.h"
#include "emergency.h"
#include "digifiz_watchdog.h"
#include "vehicle_data.h"
#include "kline.c"
#include "gear_estimator.h"
#include "protocol.h"

#include "millis.h"

#include "nvs_wifi_connect.h"

#include "soc/rtc.h"

int i = 0;
int saveParametersCounter = 0;
uint16_t displaySpeedCounter = 0;
//Speed related data
uint32_t spd_m = 0;
float spd_m_speedometer = 0;
int spd_m_speedometerCnt = 0; //spd_m_speedometerCnt
float current_averageSpeed = 0;

// Gear change display control
int last_displayed_gear = 0;
uint8_t gear_blink_toggles = 0;
uint32_t gear_blink_last_millis = 0;
int gear_blink_value = 0;
bool gear_blink_show = false;
uint8_t gear_refuel_toggles = 0;
uint32_t gear_refuel_last_millis = 0;
int gear_refuel_value = 0;
bool gear_refuel_show = false;
uint32_t refuel_blink_last_millis = 0;
bool refuel_blink_visible = true;
bool refuel_low_active = false;


//RPM-related data
float averageRPM = 0;
int averageRPMCnt = 0;
uint32_t rpm = 0;
long clockDot;
int test = 1;
int sinceStart_hours = 99;
int sinceStart_minutes = 99;

int16_t seconds_block1;
int16_t seconds_block2;

bool clockRunning;
struct tm saved_time1;
struct tm saved_time2;
uint8_t fuel = 0;

#define MAIN_TASK_DELAY_MS 1000 // 1 second delay
#define DIGIFIZ_TASK_DELAY_MS 1000 // 0.1 second delay
#define ADC_TASK_DELAY_MS 10 // 0.01 second delay
#define DISPLAY_UPDATE_DELAY_MS (1000 / 32) // 32 Hz rate calculation

SemaphoreHandle_t displayMutex; // Mutex to protect access to display

// Get current time from RTC and print hours and minutes
void set_time() {
    time_t now;
    struct tm timeinfo;
    time(&now);
    localtime_r(&now, &timeinfo);
    printf("Current time: %02d:%02d\n", timeinfo.tm_hour, timeinfo.tm_min);
    // Convert current time to struct tm
    struct tm *current_time = localtime(&now);

    // Convert both current time and saved time to time_
    time_t saved_t1 = mktime(&saved_time1);
    time_t saved_t2 = mktime(&saved_time2);
    time_t current_time_seconds = mktime(current_time);

    // Calculate the difference in seconds
    double diff_seconds1 = difftime(current_time_seconds, saved_t1)+seconds_block1;
    double diff_seconds2 = difftime(current_time_seconds, saved_t2)+seconds_block2;

    // Convert the difference to hours and minutes

    int diff_minutes = 0;
    
    if (digifiz_parameters.mfaBlock.value)
    {
        diff_minutes = diff_seconds2 / 60;
    }
    else
    {
        diff_minutes = diff_seconds1 / 60;
    }
    
    int diff_hours = diff_minutes / 60;
    diff_minutes %= 60;

    // Handle negative differences if the saved time is in the future
    if (diff_seconds1 < 0) {
        diff_hours = -diff_hours;
        diff_minutes = -diff_minutes;
    }

    //printf("time:%u:%u\n",timeinfo.tm_hour,timeinfo.tm_min);
    setClockData(timeinfo.tm_hour,timeinfo.tm_min);
    
    sinceStart_hours = diff_hours;
    sinceStart_minutes = diff_minutes;
    digifiz_status.duration[0]=(uint16_t)fabs(diff_seconds1);
    digifiz_status.duration[1]=(uint16_t)fabs(diff_seconds2);
}

// Shutdown handler function
void shutdown_handler(void)
{
    ESP_LOGI("SHUTDOWN_HANDLER", "Running shutdown handler...");

    // Stop and deinitialize Timer
    xSemaphoreTake(displayMutex, portMAX_DELAY); // Take the mutex
    deinit_leds();
    deinit_tacho_gpio();
    deinit_gptimer();
#ifdef DIGIFIZ_PARTITION_LAYOUT_8MB
    oscilloscope_deinit();
#endif
    // Disconnect and deinitialize Wi-Fi
    ESP_ERROR_CHECK(esp_wifi_stop());
    ESP_ERROR_CHECK(esp_wifi_deinit());
}


//100 Hz loop
void adcLoop(void *pvParameters) {
    vTaskDelay(pdMS_TO_TICKS(300));
    xSemaphoreTake(displayMutex, portMAX_DELAY); // Take the mutex
    read_initial_adc_values();
    log_sensor_data();
    xSemaphoreGive(displayMutex); // Give back the mutex
    vTaskDelay(pdMS_TO_TICKS(100));
    while(1) {
        // Print current time in hours and minutes
        // Read ADC values from multiple pins
        xSemaphoreTake(displayMutex, portMAX_DELAY); // Take the mutex
        processADC();
        set_coolant_temp_c(getCoolantTemperature());
        set_oil_temp_c(getOilTemperature());
        set_ambient_temp_c(getAmbientTemperature());
        set_speed_kmh(spd_m_speedometer);
        set_speed_raw(spd_m);
        set_rpm(rpm);
        set_fuel_level_l(getLitresInTank());
        set_uptime_h(digifiz_status.uptime);
        set_mileage_km(digifiz_status.mileage);
        set_fuel_consumption_l100(getFuelConsumption());
        set_intake_voltage_v(getIntakeVoltage());
        set_fuel_pressure_bar(getFuelPressure());
        #ifdef DIGIFIZ_REFIZ_DISPLAY
        refiz_uart_sender_trigger();
        #elif defined(DIGIFIZ_NCA_DISPLAY)
        nca_uart_publisher_trigger();
        #endif
        xSemaphoreGive(displayMutex); // Give back the mutex
        
        vTaskDelay(pdMS_TO_TICKS(ADC_TASK_DELAY_MS));
    }
}

//1 Hz loop
void digifizLoop(void *pvParameters) {
    TickType_t oneHz_lastWakeTime;
    const TickType_t oneHz_rateCalculationPeriod = pdMS_TO_TICKS(DIGIFIZ_TASK_DELAY_MS);
    while(1) {
        oneHz_lastWakeTime = xTaskGetTickCount();
        // Print current time in hours and minutes
        xSemaphoreTake(displayMutex, portMAX_DELAY); // Take the mutex
        set_time();
        setRPMData(averageRPM);
        digifiz_status.mileage+=spd_m;
        digifiz_status.daily_mileage[digifiz_parameters.mfaBlock.value]+=spd_m;
#ifdef AVERAGE_CONSUMPTION_L100KM
        digifiz_status.averageConsumption[digifiz_parameters.mfaBlock.value] += 
                0.01f*(getCurrentIntakeFuelConsumption()-digifiz_status.averageConsumption[digifiz_parameters.mfaBlock.value]);//getFuelConsumption()*digifiz_parameters.tankCapacity;
#endif
#ifdef CURRENT_CONSUMPTION_L100KM
        digifiz_parameters.averageConsumption[digifiz_parameters.mfaBlock.value] = getCurrentIntakeFuelConsumption();//getFuelConsumption()*digifiz_parameters.tankCapacity;
#endif
        setMileage(uptimeDisplayEnabled ? (digifiz_status.uptime/3600) : (digifiz_status.mileage/3600)); //to km
#if defined(AUDI_DISPLAY) || defined(AUDI_RED_DISPLAY)
        setDailyMileage((uint16_t)(digifiz_parameters.daily_mileage[digifiz_parameters.mfaBlock.value]/3600));
#endif

        saveParametersCounter++;
        setBacklight(digifiz_parameters.backlight_on.value ? true : false);
        if (saveParametersCounter==EEPROM_SAVE_INTERVAL)
        {
            digifiz_status.averageSpeed[digifiz_parameters.mfaBlock.value] = current_averageSpeed;
            saveParameters();
            saveParametersCounter=0;
            //pressMFAMode();
            //setAudiOptions(0x6);
        }
        checkEmergency(rpm);
#ifdef DIGIFIZ_NEXT_DISPLAY
        if (digifiz_parameters.additionalSignals.value != 1)
#endif
        setMFABlock(digifiz_parameters.mfaBlock.value ? 0 : 1); //in display h
        displayMFAClock();
        displayMFAType(uptimeDisplayEnabled ? 6 : digifiz_parameters.mfaState.value);
        //printf("Reg in: %u %u %u\n", digifiz_reg_in.bytes[0], digifiz_reg_in.bytes[1], digifiz_reg_in.mfaReset);
        check_invalidate_power_time();
        xSemaphoreGive(displayMutex); // Give back the mutex
        
        device_sleep_dump();

        //pressMFAMode();
        // Read ADC values from multiple pins
        //vTaskDelay(pdMS_TO_TICKS(DIGIFIZ_TASK_DELAY_MS));
        
        if (getBuzzerEnabled())
        {
            buzzerToggle();
        }
        vTaskDelayUntil(&oneHz_lastWakeTime, oneHz_rateCalculationPeriod);
    }
}

//32 Hz loop
void displayUpdate(void *pvParameters) {
    TickType_t lastWakeTime;
    const TickType_t rateCalculationPeriod = pdMS_TO_TICKS(DISPLAY_UPDATE_DELAY_MS);
    while(1) {
        lastWakeTime = xTaskGetTickCount();
        xSemaphoreTake(displayMutex, portMAX_DELAY); // Take the mutex
        spd_m = readLastSpeed();
        if (spd_m>0)
        {
            spd_m *= digifiz_parameters.speedCoefficient.value; //to kmh (or to miles? - why not)
            if (digifiz_parameters.option_miles.value)
                spd_m *= 0.6214;
            spd_m /= 100;
            if (digifiz_parameters.speed_min_threshold_value.value > 0 &&
                spd_m < digifiz_parameters.speed_min_threshold_value.value)
            {
                spd_m = 0;
            }
        }

        if (!digifiz_parameters.option_testmode_on.value)
        {
            rpm = readLastRPM(); 
        }
        //For test fuel intake
        //spd_m_speedometer = 60.0f;

        if (rpm>0)
        {
            if((getRPMDispertion()<digifiz_parameters.medianDispFilterThreshold.value)) //30 or LESS!!!
            {
                //50 Hz - 1500 rev/min
                float rpm_quadratic_coeff = digifiz_parameters.rpmQuadraticCoefficient.value / 100000.0f;
                float rpm_linear_coeff = digifiz_parameters.rpmCoefficient.value / 100.0f; // 4 cylinder motor, 60 sec in min, 2 strokes per revolution
                float rpm_raw = rpm;
                rpm = (rpm_quadratic_coeff * rpm_raw * rpm_raw) + (rpm_linear_coeff * rpm_raw);

                float rpm_delta = (float)rpm - averageRPM;
                uint16_t rpm_filter = (rpm_delta >= 0.0f)
                    ? digifiz_parameters.rpmFilterK.value
                    : digifiz_parameters.rpmFallingFilterK.value;
                averageRPM += (rpm_delta * rpm_filter) / 1000.0f;
            }
        }
        else
        {
            averageRPM += (0-averageRPM)*0.5;
        }

        if (digifiz_parameters.speed_rpm_mode.value != 0) {
            gear_speed_emulator_set_rpm(averageRPM);
            spd_m = (uint32_t)gear_speed_emulator_get_speed();
        }
        // Apply the display LPF once per 32 Hz cycle for either speed source.
        // Keep spd_m unfiltered for mileage and gear estimation, as on A2560.
        if (!digifiz_parameters.option_testmode_on.value) {
            spd_m_speedometer = speed_filter_update(spd_m_speedometer, (float)spd_m,
                                                    digifiz_parameters.speedFilterK.value);
        }
        gear_estimator_set_input(averageRPM, spd_m);

        bool showGearInRefuel = digifiz_parameters.option_gear_indicator_in_refuel.value;
        int current_gear = gear_estimator_get_current_gear();
        if (digifiz_parameters.option_gear_change_indicator.value && current_gear != last_displayed_gear) {
            last_displayed_gear = current_gear;
            if (showGearInRefuel) {
                gear_refuel_value = current_gear;
                gear_refuel_toggles = 5; // show gear three times
                gear_refuel_last_millis = millis();
                gear_refuel_show = false;
                gear_blink_toggles = 0;
                if (!refuel_low_active) {
                    setRefuelGear((int8_t)gear_refuel_value);
                }
            } else {
                gear_blink_value = current_gear;
                gear_blink_toggles = 5; // show gear three times
                gear_blink_last_millis = millis();
                gear_blink_show = true;
                setSpeedometerGear((int8_t)gear_blink_value);
            }
        }

        //For test fuel intake
#ifdef TESTMODE
        averageRPM = 3000.0f;
#endif

        displaySpeedCounter++;
        // The divider defaults to 16, matching the original Digifiz's 2 Hz update rate.
        if (displaySpeedCounter >= digifiz_parameters.speedDisplayUpdateDivider.value)
        {
            setSpeedometerData((uint16_t)spd_m_speedometer);
            current_averageSpeed += (spd_m_speedometer-current_averageSpeed)*0.01;
            if (digifiz_parameters.option_testmode_on.value)
            {
                spd_m_speedometer+=1;
                if (spd_m_speedometer>499)
                    spd_m_speedometer=0;
                rpm+=100;
                if (rpm>8000)
                    rpm=0;
            }

            displaySpeedCounter = 0;
        }

        if (!showGearInRefuel && gear_blink_toggles>0) {
            uint32_t now = millis();
            if (now - gear_blink_last_millis >= 250) {
                gear_blink_last_millis = now;
                if (!gear_blink_show) {
                    setSpeedometerGear(gear_blink_value);
                }
                gear_blink_show = !gear_blink_show;
                gear_blink_toggles--;
            }
        }

        

        bool refuel_indicator_managed = false;
        bool wasRefuelLow = refuel_low_active;
        bool lowFuel = false;
        bool criticalFuel = false;
        float fuel_level = 0.0f;
        float lowFuelThreshold = 0.0f;
        float criticalFuelThreshold = 0.0f;

        if (digifiz_parameters.option_gallons.value)
        {
            fuel_level = getGallonsInTank();
            fuel = (uint8_t)fuel_level;
            lowFuelThreshold = digifiz_parameters.fuel_low_threshold_gallons.value;
            criticalFuelThreshold = digifiz_parameters.fuel_critical_threshold_gallons.value;
        }
        else
        {
            fuel_level = getLitresInTank();
            fuel = (uint8_t)fuel_level;
            lowFuelThreshold = digifiz_parameters.fuel_low_threshold_liters.value;
            criticalFuelThreshold = digifiz_parameters.fuel_critical_threshold_liters.value;
        }

        lowFuel = (fuel_level < lowFuelThreshold);
        criticalFuel = (fuel_level < criticalFuelThreshold);

        if (lowFuel)
        {
            if (!wasRefuelLow)
            {
                refuel_blink_last_millis = millis();
                refuel_blink_visible = true;
            }

            refuel_low_active = true;
            gear_refuel_toggles = 0;
            refuel_indicator_managed = true;

            bool shouldBlink = criticalFuel && digifiz_parameters.option_refuel_blink.value;
#ifdef DIGIFIZ_NEXT_DISPLAY
            // New fuel color modes keep the glyph visible and use the shared clock.
            shouldBlink = shouldBlink && digifiz_parameters.fuelColorChangeMode.value == 0;
#endif

            if (shouldBlink)
            {
                uint32_t now = millis();
                if (now - refuel_blink_last_millis >= 500)
                {
                    refuel_blink_last_millis = now;
                    refuel_blink_visible = !refuel_blink_visible;
                }

                if (refuel_blink_visible)
                {
                    setRefuelSign(true);
                }
                else
                {
                    setRefuelSign(false);
                }
            }
            else
            {
                setRefuelSign(true);
                refuel_blink_visible = true;
            }
        }
        else
        {
            if (wasRefuelLow)
            {
                setRefuelSign(false);
                refuel_blink_visible = true;
            }

            refuel_low_active = false;

            if (showGearInRefuel && gear_refuel_toggles > 0)
            {
                refuel_indicator_managed = true;
                uint32_t now = millis();
                if (now - gear_refuel_last_millis >= 250)
                {
                    gear_refuel_last_millis = now;
                    if (gear_refuel_show)
                    {
                        setRefuelSign(false);
                    }
                    else
                    {
                        setRefuelGear(gear_refuel_value);
                    }
                    gear_refuel_show = !gear_refuel_show;
                    gear_refuel_toggles--;
                }
            }
        }

        if (!refuel_indicator_managed)
        {
            setRefuelSign(false);
        }

        setFuel(fuel);
        setCoolantData(getDisplayedCoolantTemp());
        processIndicators();

        //Gradually increase power
        if (millis()>2000)
        {
            setBrightness(getBrightnessLevel());
        }
        else if (millis()>300)
        {
            setBrightness(6);
        }
        else
        {
            setBrightness(0);
        }

        setRPMData(averageRPM);
        applyCheckEngineAction();
        fireDigifiz();
        setMFAType(uptimeDisplayEnabled ? 6 : digifiz_parameters.mfaState.value);
        processMFA();
        setDot((millis() % 1000U) < 500U);
        regout_all(digifiz_reg_out.byte);
        regin_read(digifiz_reg_in.bytes);
        //protocolParse();
        xSemaphoreGive(displayMutex); // Give back the mutex
        
        // Wait until it's time to perform the next iteration
        vTaskDelayUntil(&lastWakeTime, rateCalculationPeriod);
    }
}


void initDigifiz(void)
{
    ESP_LOGI(LOG_TAG, "initDigifiz started");
    spd_m = 0;
    rpm = 0;
    spd_m_speedometer = 0;
    spd_m_speedometerCnt = 0;
    averageRPM = 0;
    averageRPMCnt = 0;
    time_t current_time_t;
    time(&current_time_t);
    // Convert current time to struct tm
    localtime_r(&current_time_t, &saved_time1);
    localtime_r(&current_time_t, &saved_time2);
    seconds_block1 = digifiz_status.duration[0];
    seconds_block2 = digifiz_status.duration[1];
    printf("Sec block1,2: %u %u", seconds_block1, seconds_block2);
    current_averageSpeed = digifiz_status.averageSpeed[digifiz_parameters.mfaBlock.value];
    digifiz_reg_out.byte = 0;
    ESP_LOGI(LOG_TAG, "initDigifiz ended");
}

void digifizWebserver(void *pvParameters)
{
    // If we just woke up from sleep, enable WiFi
    if (esp_reset_reason() == ESP_RST_DEEPSLEEP) {
        nvs_wifi_set_auto_shutdown(digifiz_parameters.wifi_auto_off.value);  // Enable auto-shutdown by default after sleep
        ESP_LOGI("WiFi", "Waking from deep sleep, enabling WiFi");
    }

    digifiz_wifi_connect();

    // Previous state to detect changes
    bool previous_auto_off_state = false;

    while (1)
    {
        // Check if auto-off parameter changed
        if (digifiz_parameters.wifi_auto_off.value != previous_auto_off_state) {
            previous_auto_off_state = digifiz_parameters.wifi_auto_off.value;
            nvs_wifi_set_auto_shutdown(previous_auto_off_state);
            ESP_LOGI("WiFi", "Auto-shutdown %s", previous_auto_off_state ? "enabled" : "disabled");
            
            if (previous_auto_off_state) {
                // If enabling auto-off, start the timer immediately
                nvs_wifi_reset_timer();
            }
        }

        vTaskDelay(MAIN_TASK_DELAY_MS / portTICK_PERIOD_MS);
    }
}

void on_cpu_0(void *pvParameters)
{
    xTaskCreatePinnedToCore(digifizWebserver, "digifizWebserver", 8192, NULL, 3, NULL, 0);
    while (1) 
    {
        vTaskDelay(MAIN_TASK_DELAY_MS / portTICK_PERIOD_MS);
    }
}

void initGearEstimator(void) {
    float coefficients[MAX_GEARS];
    
    // Convert integer coefficients from parameters to float
    // Reverse gear
    //coefficients[0] = digifiz_parameters.r_gear_coefficient.value / 10000.0f;
    // Forward gears 1-6
    coefficients[0] = digifiz_parameters.gear1_coefficient.value / 100000.0f;
    coefficients[1] = digifiz_parameters.gear2_coefficient.value / 100000.0f;
    coefficients[2] = digifiz_parameters.gear3_coefficient.value / 100000.0f;
    coefficients[3] = digifiz_parameters.gear4_coefficient.value / 100000.0f;
    coefficients[4] = digifiz_parameters.gear5_coefficient.value / 100000.0f;
    coefficients[5] = digifiz_parameters.gear6_coefficient.value / 100000.0f;
    

    // Initialize gear estimator
    gear_estimator_init();
    
    // Set coefficients
    gear_estimator_set_coefficients(coefficients, MAX_GEARS);
    gear_speed_emulator_init(digifiz_parameters.speed_rpm_mode.value);
}

void initAndCheckRTC(void)
{
    const uint32_t cal_cycles = 3000;   
    uint32_t cal = rtc_clk_cal(RTC_CAL_32K_XTAL, cal_cycles);
    if (cal == 0) {
        setRTCAlive(false);
        ESP_LOGE(TAG, "XTAL32K calibration failed (returned 0) -> crystal not running / not selected");
        return;
    }
    ESP_LOGI(TAG, "XTAL32K calibration OK: cal=%" PRIu32, cal);
    setRTCAlive(true);
}

void on_cpu_1(void *pvParameters)
{
    displayMutex = xSemaphoreCreateMutex(); // Create the mutex
    initAndCheckRTC();
    initEEPROM(); //Start memory container
    device_restore_power_time();
    startMFAOperationPause();
    save_power_time();
    initGearEstimator();
    initADC();
    initDisplay();
    initDigifiz();
    gpio_install_isr_service(0);
    initSpeedometer();
    initTacho();
#ifdef DIGIFIZ_PARTITION_LAYOUT_8MB
    oscilloscope_init();
#endif
    initDeviceSleep();
    initRegInOut();
    //CRUCIAL! without it power is not set
    device_sleep_dump();
    device_power_enable(true);
    // Check if MFA MODE button is held during startup for factory reset
    {
        regin_read(digifiz_reg_in.bytes);
        if (digifiz_reg_in.mfaMode == 0) {
            ESP_LOGW(LOG_TAG, "MFA MODE held, starting factory reset countdown");
            uint32_t start = millis();
            while ((millis() - start) < 10000) {
                regin_read(digifiz_reg_in.bytes);
                if (digifiz_reg_in.mfaMode != 0) {
                    ESP_LOGI(LOG_TAG, "MFA MODE released, aborting reset");
                    break;
                }
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            if (digifiz_reg_in.mfaMode == 0) {
                ESP_LOGW(LOG_TAG, "Factory reset triggered");
                load_defaults();
                saveParameters();
                reinit_load_default_color_scheme();
                compileColorScheme();
            }
        }
    }
    device_sleep_dump();

#ifdef DIGIFIZ_NEXT_DISPLAY
    updateAdditionalSignals(digifiz_parameters.additionalSignals.value == 1);
#endif
    initVehicleJSON();
    ble_module_init();
    //initKline();

#if defined(DIGIFIZ_NEXT_DISPLAY) || defined(DIGIFIZ_REFIZ_DISPLAY)
    if (digifiz_parameters.startupBootCheck.value) {
        /* No normal display/ADC loops can overwrite this one-shot frame yet. */
        xSemaphoreTake(displayMutex, portMAX_DELAY);
        startupBootCheckFrame();
        vTaskDelay(pdMS_TO_TICKS(STARTUP_BOOT_CHECK_MS));
        fireDigifiz();
#ifdef DIGIFIZ_REFIZ_DISPLAY
        refiz_uart_sender_trigger();
#endif
        xSemaphoreGive(displayMutex);
    }
#endif

    xTaskCreatePinnedToCore(digifizLoop, "digifizLoop", 4096, NULL, 1, NULL, 1);
    xTaskCreatePinnedToCore(displayUpdate, "displayUpdate", 4096, NULL, 10, NULL, 1);
    xTaskCreatePinnedToCore(adcLoop, "adcLoop", 4096, NULL, 3, NULL, 1);

    while (1) 
    {
        vTaskDelay(MAIN_TASK_DELAY_MS / portTICK_PERIOD_MS);
    }
}

void app_main(void)
{
    // Create the mutex for watchdog synchronization
    watchdog_mutex_create();

    // Initialize the watchdog timer
    if (watchdog_init() != ESP_OK) {
        ESP_LOGE("Watchdog", "Failed to initialize watchdog timer");
        return;
    }

    const esp_partition_t *partition = esp_ota_get_running_partition();
	printf("Currently running partition: %s\r\n", partition->label);
    esp_ota_img_states_t ota_state;
	if (esp_ota_get_state_partition(partition, &ota_state) == ESP_OK) {
		if (ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
			esp_ota_mark_app_valid_cancel_rollback();
		}
	}
    xTaskCreatePinnedToCore(on_cpu_0, "on_cpu_0", 4096, NULL, 3, NULL,0);
    xTaskCreatePinnedToCore(on_cpu_1, "on_cpu_1", 4096*2, NULL, 3, NULL,1);
    ESP_ERROR_CHECK(esp_register_shutdown_handler(shutdown_handler));
    while (1) 
    {
        watchdog_update();
        vTaskDelay(MAIN_TASK_DELAY_MS / portTICK_PERIOD_MS);
        //printf("app_main\n");
    }
}

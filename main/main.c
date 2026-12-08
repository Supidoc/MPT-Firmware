/************************************************************
 * @file    main.c
 * @brief   Application entry point: initializes the hardware and services and wires them together
 * @author  dg
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "battery.h"
#include "bq27441.h"
#include "clock.h"
#include "counter_store.h"
#include "display.h"
#include "gui.h"
#include "i2c.h"
#include "input.h"
#include "rv8263.h"
#include "spi2.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define DEBUG_LED_BLINK_PERIOD_MS 1000

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void app_ui_init(lv_display_t *display);
static bool app_clock_set_local(const struct tm *local);
#if CONFIG_DEBUG_LED_ON
static void debug_led_task(void *arg);
#endif

/*****************************
 *     Private Variables     *
 *****************************/
static const char *TAG = "main";
static bq27441_handle_t s_bq27441_handle;
static rv8263_handle_t s_rv8263_handle;

/** What the GUI may use: counter persistence in NVS and the RTC-backed clock. */
static const gui_services_t s_gui_services = {
    .counter_store = {
        .load = counter_store_load,
        .save = counter_store_save,
        .flush = counter_store_flush,
    },
    .clock = {
        .is_valid = clock_is_valid,
        .set_local = app_clock_set_local,
    },
};

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void app_main(void)
{
    ESP_ERROR_CHECK(counter_store_init());
    ESP_ERROR_CHECK(spi2_init());
    ESP_ERROR_CHECK(input_init());

    i2c_master_bus_handle_t i2c_bus;
    ESP_ERROR_CHECK(i2c_init(&i2c_bus));

    const bq27441_config_t bq27441_config = {
        .i2c_address = CONFIG_BQ27441_I2C_ADDRESS,
        .i2c_speed_hz = CONFIG_I2C_CLOCK_SPEED_HZ,
        .design_capacity_mah = CONFIG_BATTERY_DESIGN_CAPACITY,
        .terminate_voltage_mv = CONFIG_BATTERY_TERMINATE_VOLTAGE,
        .taper_current_ma = CONFIG_BATTERY_TAPER_CURRENT,
    };
    ESP_ERROR_CHECK(bq27441_init(i2c_bus, &bq27441_config, &s_bq27441_handle));
    ESP_ERROR_CHECK(battery_init(&s_bq27441_handle));

    // Not fatal: without the RTC the device still works, the clock just isn't kept across power cycles
    esp_err_t err = rv8263_init(i2c_bus, CONFIG_RV8263_I2C_ADDRESS, &s_rv8263_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "RTC not available (%s)", esp_err_to_name(err));
    }
    ESP_ERROR_CHECK(clock_init(err == ESP_OK ? &s_rv8263_handle : NULL));

    ESP_ERROR_CHECK(lcd_init(app_ui_init));

#if CONFIG_DEBUG_LED_ON
    xTaskCreate(debug_led_task, "debug_led", 2048, NULL, tskIDLE_PRIORITY + 1, NULL);
#endif
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Build the UI and attach the keypad. Runs in the LVGL task once the display is ready.
 */
static void app_ui_init(lv_display_t *display)
{
    (void)display;

    gui_init(&s_gui_services);
    input_create_keypad_indev(gui_get_input_group());
}

/**
 * @brief Adapt clock_set_local() to the GUI's ESP-free callback signature.
 */
static bool app_clock_set_local(const struct tm *local)
{
    return clock_set_local(local) == ESP_OK;
}

#if CONFIG_DEBUG_LED_ON
/**
 * @brief Blink the debug LED to show the firmware is alive.
 */
static void debug_led_task(void *arg)
{
    (void)arg;

    gpio_config_t gpio_cfg = {
        .pin_bit_mask = (1ULL << CONFIG_DEBUG_LED_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&gpio_cfg));

    int level = 0;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(DEBUG_LED_BLINK_PERIOD_MS));
        level = !level;
        gpio_set_level(CONFIG_DEBUG_LED_GPIO, level);
    }
}
#endif

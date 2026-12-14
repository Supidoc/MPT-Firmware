/************************************************************
 * @file    main.c
 * @brief   Application entry point: initializes the hardware and services and wires them together
 * @author  dg
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include <string.h>
#include "sdkconfig.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "backlight.h"
#include "battery.h"
#include "bq27441.h"
#include "clock.h"
#include "counter_history.h"
#include "counter_store.h"
#include "display.h"
#include "gui.h"
#include "i2c.h"
#include "input.h"
#include "rv8263.h"
#include "settings_store.h"
#include "shell.h"
#include "spi2.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define DEBUG_LED_BLINK_PERIOD_MS 1000

_Static_assert(GUI_COUNTER_MAX == COUNTER_STORE_MAX_COUNTERS, "GUI and store counter limits differ");
_Static_assert(GUI_COUNTER_NAME_MAX == COUNTER_NAME_MAX, "GUI and store name lengths differ");
_Static_assert(GUI_HISTORY_RANGE_HOUR == (int)COUNTER_HISTORY_RANGE_HOUR
               && GUI_HISTORY_RANGE_DAY == (int)COUNTER_HISTORY_RANGE_DAY
               && GUI_HISTORY_RANGE_WEEK == (int)COUNTER_HISTORY_RANGE_WEEK
               && GUI_HISTORY_RANGE_MONTH == (int)COUNTER_HISTORY_RANGE_MONTH
               && GUI_HISTORY_RANGE_YEAR == (int)COUNTER_HISTORY_RANGE_YEAR, "GUI and history ranges differ");
_Static_assert(GUI_HISTORY_MAX_POINTS >= COUNTER_HISTORY_MAX_POINTS, "GUI history buffer too small");

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void app_ui_init(lv_display_t *display);
static bool app_clock_set_local(const struct tm *local);
static void app_set_backlight(uint8_t percent, uint32_t fade_ms);
static void app_settings_set(const char *key, int32_t value);
static size_t app_counter_list(gui_counter_info_t *out, size_t max);
static bool app_counter_add(const char *name, uint8_t *id);
static void app_history_record(uint8_t id, int32_t delta);
static size_t app_history_get(uint8_t id, gui_history_range_t range, int32_t *out, size_t max,
                              time_t *first_bucket_start);
static void app_history_clear(uint8_t id);
static void app_factory_reset(void);
#if CONFIG_DEBUG_LED_ON
static void debug_led_task(void *arg);
#endif

/*****************************
 *     Private Variables     *
 *****************************/
static const char *TAG = "main";
static bq27441_handle_t s_bq27441_handle;
static rv8263_handle_t s_rv8263_handle;

/**
 * What the GUI may use: counter, history and settings persistence in NVS, the RTC-backed clock and
 * the backlight.
 */
static const gui_services_t s_gui_services = {
    .counter_store = {
        .list = app_counter_list,
        .add = app_counter_add,
        .rename = counter_store_rename,
        .remove = counter_store_delete,
        .load = counter_store_load,
        .save = counter_store_save,
        .flush = counter_store_flush,
    },
    .history = {
        .record = app_history_record,
        .get = app_history_get,
        .clear = app_history_clear,
        .flush = counter_history_flush,
    },
    .clock = {
        .is_valid = clock_is_valid,
        .set_local = app_clock_set_local,
    },
    .display = {
        .set_backlight = app_set_backlight,
        .dim_percent = CONFIG_BACKLIGHT_DIM_PERCENT,
    },
    .settings = {
        .get = settings_store_get_int,
        .set = app_settings_set,
    },
    .system = {
        .factory_reset = app_factory_reset,
    },
};

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void app_main(void)
{
    // Drive the backlight low first: it stays off until the GUI has drawn its first frame
    ESP_ERROR_CHECK(backlight_init());
    ESP_ERROR_CHECK(counter_store_init()); // also initializes (and if needed erases) the NVS partition
    ESP_ERROR_CHECK(settings_store_init());
    // Not fatal: without its partition (e.g. an old partition table) the history is kept in RAM only
    esp_err_t err = counter_history_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Counter history not saved (%s)", esp_err_to_name(err));
    }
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
    err = rv8263_init(i2c_bus, CONFIG_RV8263_I2C_ADDRESS, &s_rv8263_handle);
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
 *        gui_init() draws the first frame and then turns the backlight on at the saved brightness.
 */
static void app_ui_init(lv_display_t *display)
{
    (void)display;

    gui_init(&s_gui_services);
    input_create_keypad_indev(gui_get_input_group(), gui_shell_filter_key);
}

/**
 * @brief Adapt backlight_set_percent() to the GUI's ESP-free callback signature.
 */
static void app_set_backlight(uint8_t percent, uint32_t fade_ms)
{
    esp_err_t err = backlight_set_percent(percent, fade_ms);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set backlight: %s", esp_err_to_name(err));
    }
}

/**
 * @brief Adapt settings_store_set_int() to the GUI's ESP-free callback signature (it logs errors itself).
 */
static void app_settings_set(const char *key, int32_t value)
{
    (void)settings_store_set_int(key, value);
}

/**
 * @brief Adapt clock_set_local() to the GUI's ESP-free callback signature.
 */
static bool app_clock_set_local(const struct tm *local)
{
    return clock_set_local(local) == ESP_OK;
}

/**
 * @brief Adapt counter_store_get_list() to the GUI's ESP-free counter info type.
 */
static size_t app_counter_list(gui_counter_info_t *out, size_t max)
{
    counter_store_info_t list[COUNTER_STORE_MAX_COUNTERS];
    size_t count = counter_store_get_list(list, COUNTER_STORE_MAX_COUNTERS);
    count = count < max ? count : max;

    for (size_t i = 0; i < count; i++) {
        out[i].id = list[i].id;
        strlcpy(out[i].name, list[i].name, sizeof(out[i].name));
    }
    return count;
}

/**
 * @brief Add a counter. Erases any history left behind by an earlier counter with the same id
 *        (the GUI clears it on delete, but the device may have lost power in between), so the new
 *        counter starts clean.
 */
static bool app_counter_add(const char *name, uint8_t *id)
{
    uint8_t new_id;
    if (!counter_store_add(name, &new_id)) {
        return false;
    }
    (void)counter_history_clear(new_id);
    if (id != NULL) {
        *id = new_id;
    }
    return true;
}

/**
 * @brief Record a count in the history, but only while the clock is set: without the time the
 *        buckets would be meaningless.
 */
static void app_history_record(uint8_t id, int32_t delta)
{
    if (clock_is_valid()) {
        counter_history_record(id, delta);
    }
}

/**
 * @brief Adapt counter_history_get() to the GUI's range type.
 */
static size_t app_history_get(uint8_t id, gui_history_range_t range, int32_t *out, size_t max,
                              time_t *first_bucket_start)
{
    return counter_history_get(id, (counter_history_range_t)range, out, max, first_bucket_start);
}

/**
 * @brief Adapt counter_history_clear() to the GUI's callback signature (it logs errors itself).
 */
static void app_history_clear(uint8_t id)
{
    (void)counter_history_clear(id);
}

/**
 * @brief Erase counters, their history and settings, forget the time and restart: the device then
 *        boots like the first time (intro, set-time prompt, counter app with the default counters).
 *        Runs in the LVGL task; does not return.
 */
static void app_factory_reset(void)
{
    ESP_LOGW(TAG, "Factory reset");
    esp_err_t err = counter_store_erase_all();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Erasing the counters failed: %s", esp_err_to_name(err));
    }
    err = counter_history_erase_all();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Erasing the counter history failed: %s", esp_err_to_name(err));
    }
    err = settings_store_erase_all();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Erasing the settings failed: %s", esp_err_to_name(err));
    }
    err = clock_invalidate();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Invalidating the clock failed: %s", esp_err_to_name(err));
    }

    (void)backlight_set_percent(0, 0);
    esp_restart();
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

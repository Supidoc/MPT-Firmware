/************************************************************
 * @file    display.c
 * @brief   NV3007 LCD over SPI2 and the LVGL task that drives it
 * @author  dg
 * @date    01 Oct 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "display.h"
#include "sdkconfig.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/**
* @brief Size of the partial buffer for LVGL
* This macro defines the size of the partial buffer used by LVGL for rendering the display.
* The times 2 is for RGB565 format, which uses 2 bytes per pixel. LVGL Recommends using a buffer size of at least 1/10th of the screen size for optimal performance.
*/
#define LCD_PARTIAL_BUFFER_SIZE (CONFIG_LCD_WIDTH * CONFIG_LCD_HEIGHT * 2 / CONFIG_LCD_PARTIAL_BUFFER_DIVIDER)

/* Each LVGL buffer is sent to the panel as one SPI DMA transaction */
_Static_assert(LCD_PARTIAL_BUFFER_SIZE <= CONFIG_SPI2_MAX_TRANSFER_SIZE,
               "LVGL buffer exceeds SPI2_MAX_TRANSFER_SIZE: raise it or increase LCD_PARTIAL_BUFFER_DIVIDER");

/**
 * @brief LCD display rotation
 * This macro defines the rotation of the LCD display based on the configuration settings.
 * It can be set to 0, 90, 180, or 270 degrees.
 */
#if defined(CONFIG_LCD_ROTATION_NONE)
#define LCD_DISPLAY_ROTATION LV_DISPLAY_ROTATION_0
#elif defined(CONFIG_LCD_ROTATION_90)
#define LCD_DISPLAY_ROTATION LV_DISPLAY_ROTATION_90
#elif defined(CONFIG_LCD_ROTATION_180)
#define LCD_DISPLAY_ROTATION LV_DISPLAY_ROTATION_180
#elif defined(CONFIG_LCD_ROTATION_270)
#define LCD_DISPLAY_ROTATION LV_DISPLAY_ROTATION_270
#else
#error "No LCD rotation selected"
#endif

/**
 * @brief Tag for logging
 * This tag is used for logging messages related to the display module.
 */
#define TAG "display"

/**
 * @brief Row offset of the visible area inside the NV3007's frame memory.
 */
#define LCD_NV3007_ROW_GAP 14

/**
 * @brief Duration of each phase of the hardware reset pulse.
 */
#define LCD_RESET_PULSE_MS 10

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/

static void      lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size, const uint8_t *param, size_t param_size);
static void      lcd_send_color(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size, uint8_t *param, size_t param_size);
static void      lcd_flush_wait_cb(lv_display_t *disp);
static void      lcd_wait_color_done(void);
static uint32_t  lcd_tick_get_cb(void);
static void      lcd_task(void *arg);
static esp_err_t lcd_lvgl_init(void);
static esp_err_t lcd_hardware_init(void);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/**
 * @brief Handle for the SPI device representing the LCD
 */
static spi_device_handle_t s_lcd_spi_device;

/**
 * @brief Pointer to the LVGL display structure
 */
static lv_display_t       *s_display_handle;

/**
 * @brief Task handle for the LCD task
 * This is the handle for the FreeRTOS task that handles the LCD operations.
 */
static TaskHandle_t s_lcd_task_handle = NULL;

/**
 * @brief Callback that builds the UI once LVGL is ready
 */
static lcd_ready_cb_t s_on_ready = NULL;

/**
 * @brief Pixel data transaction of the flush in progress. Must stay valid until it completes.
 */
static spi_transaction_ext_t s_color_transaction;

/**
 * @brief True while s_color_transaction is queued; the SPI bus stays acquired until it completes.
 */
static bool s_color_in_flight = false;

/**
 * @brief LVGL buffer 1
 * This is the first buffer used by LVGL for rendering the display.
 */
static uint8_t s_lvgl_buffer_1[LCD_PARTIAL_BUFFER_SIZE] __attribute__((aligned(4)));

#ifdef CONFIG_LCD_DOUBLE_BUFFERING
/**
 * @brief LVGL buffer 2
 * This is the second buffer used by LVGL for rendering the display. This buffer is only used when double buffering is enabled.
 */
static uint8_t s_lvgl_buffer_2[LCD_PARTIAL_BUFFER_SIZE] __attribute__((aligned(4)));
#endif

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t lcd_init(lcd_ready_cb_t on_ready)
{
    s_on_ready = on_ready;

    BaseType_t result = xTaskCreate(
                            lcd_task,
                            "lcd_task",
                            CONFIG_LCD_TASK_STACK_SIZE,
                            NULL,
                            CONFIG_LCD_TASK_PRIORITY,
                            &s_lcd_task_handle
                        );

    return result == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

lv_display_t *lcd_get_display(void)
{
    return s_display_handle;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Send a command to the LCD
 * Sends a command and its parameters and waits for the transfer to complete.
 * Waits for a pixel transfer in progress first, since that needs DC/X held high.
 * @param disp Pointer to the display
 * @param cmd Pointer to the command.
 * @param cmd_size Size of the command
 * @param param Pointer to the parameter.
 * @param param_size Size of the parameter
 */
static void lcd_send_cmd(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size, const uint8_t *param, size_t param_size)
{
    (void)disp;

    if (cmd == NULL || cmd_size != 1 || (param == NULL && param_size != 0)) {
        return;
    }

    lcd_wait_color_done();

    esp_err_t ret = spi_device_acquire_bus(s_lcd_spi_device, portMAX_DELAY);
    if (ret != ESP_OK) {
        return;
    }

    spi_transaction_ext_t command_transaction = {
        .base = {
            .flags = SPI_TRANS_VARIABLE_CMD | (param_size > 0 ? SPI_TRANS_CS_KEEP_ACTIVE : 0),
            .cmd = cmd[0],
        },
        .command_bits = 8,
    };

    gpio_set_level(CONFIG_LCD_DCX_GPIO, 0);
    ret = spi_device_polling_transmit(s_lcd_spi_device, &command_transaction.base);

    if (ret == ESP_OK && param_size > 0) {
        spi_transaction_ext_t data_transaction = {
            .base = {
                .flags     = SPI_TRANS_VARIABLE_CMD,
                .length    = param_size * 8,
                .tx_buffer = param,
            },
            .command_bits = 0,
        };
        gpio_set_level(CONFIG_LCD_DCX_GPIO, 1);
        ret = spi_device_polling_transmit(s_lcd_spi_device, &data_transaction.base);
    }

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Command 0x%02X failed: %s", cmd[0], esp_err_to_name(ret));
    }

    spi_device_release_bus(s_lcd_spi_device);
}

/**
 * @brief Send color data to the LCD
 * Sends the memory-write command, then queues the pixel data as one DMA transaction and
 * returns immediately, so LVGL can render the next part into the other buffer meanwhile.
 * Completion is collected in lcd_flush_wait_cb(), which LVGL calls before it needs the
 * buffer again; that is also where the bus is released.
 * @param disp Pointer to the display
 * @param cmd Pointer to the command
 * @param cmd_size Size of the command
 * @param param Pointer to the pixel data
 * @param param_size Size of the pixel data in bytes
 */
static void lcd_send_color(lv_display_t *disp, const uint8_t *cmd, size_t cmd_size, uint8_t *param, size_t param_size)
{
    if (cmd == NULL || cmd_size != 1 || param == NULL || param_size == 0 || param_size > CONFIG_SPI2_MAX_TRANSFER_SIZE) {
        lv_display_flush_ready(disp);
        return;
    }

    lcd_wait_color_done();

    esp_err_t ret = spi_device_acquire_bus(s_lcd_spi_device, portMAX_DELAY);
    if (ret != ESP_OK) {
        lv_display_flush_ready(disp);
        return;
    }

    spi_transaction_ext_t command_transaction = {
        .base = {
            .flags = SPI_TRANS_VARIABLE_CMD | SPI_TRANS_CS_KEEP_ACTIVE,
            .cmd = cmd[0],
        },
        .command_bits = 8,
    };

    gpio_set_level(CONFIG_LCD_DCX_GPIO, 0);
    ret = spi_device_polling_transmit(s_lcd_spi_device, &command_transaction.base);
    if (ret != ESP_OK) {
        spi_device_release_bus(s_lcd_spi_device);
        lv_display_flush_ready(disp);
        return;
    }

    s_color_transaction = (spi_transaction_ext_t) {
        .base = {
            .flags     = SPI_TRANS_VARIABLE_CMD,
            .length    = param_size * 8,
            .tx_buffer = param,
        },
        .command_bits = 0,
    };

    gpio_set_level(CONFIG_LCD_DCX_GPIO, 1);
    ret = spi_device_queue_trans(s_lcd_spi_device, &s_color_transaction.base, portMAX_DELAY);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to queue pixel data: %s", esp_err_to_name(ret));
        spi_device_release_bus(s_lcd_spi_device);
        lv_display_flush_ready(disp);
        return;
    }

    s_color_in_flight = true;
}

/**
 * @brief Called by LVGL (in the LVGL task) when it must wait for the current flush to finish.
 *        LVGL marks the flush as ready after this returns.
 */
static void lcd_flush_wait_cb(lv_display_t *disp)
{
    (void)disp;
    lcd_wait_color_done();
}

/**
 * @brief Block until the queued pixel transaction (if any) has been sent, then release the bus.
 */
static void lcd_wait_color_done(void)
{
    if (!s_color_in_flight) {
        return;
    }

    spi_transaction_t *done = NULL;
    esp_err_t ret = spi_device_get_trans_result(s_lcd_spi_device, &done, portMAX_DELAY);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Pixel transfer failed: %s", esp_err_to_name(ret));
    }

    spi_device_release_bus(s_lcd_spi_device);
    s_color_in_flight = false;
}

/**
 * @brief Wrapper function for esp_timer_get_time() / 1000
 * @return The current time in milliseconds.
 */
static uint32_t lcd_tick_get_cb(void)
{
    return esp_timer_get_time() / 1000;
}

/**
 * @brief Task function for handling LVGL timers
 * This function runs in a FreeRTOS task and handles LVGL timers. It calls the lv_timer_handler() function to process any pending timers and then sleeps for the appropriate amount of time until the next timer is ready.
 * @param arg Pointer to the task argument (not used).
 */
static void lcd_task(void *arg)
{
    esp_err_t err = lcd_hardware_init();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LCD hardware initialization failed: %s",
                 esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    err = lcd_lvgl_init();

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "LVGL initialization failed: %s",
                 esp_err_to_name(err));
        vTaskDelete(NULL);
        return;
    }

    if (s_on_ready != NULL) {
        s_on_ready(s_display_handle);
    }

    gpio_set_level(CONFIG_LCD_BACKLIGHT_GPIO, 1); // Turn on backlight after initialization

    while (true) {
        uint32_t time_until_next = lv_timer_handler();

        if (time_until_next == LV_NO_TIMER_READY) {
            time_until_next = LV_DEF_REFR_PERIOD;
        }

        lv_sleep_ms(time_until_next);
    }
}

static esp_err_t lcd_lvgl_init(void)
{
    lv_init();
    lv_tick_set_cb(lcd_tick_get_cb);

    s_display_handle = lv_nv3007_create(
                           CONFIG_LCD_HEIGHT,
                           CONFIG_LCD_WIDTH,
                           LV_LCD_FLAG_NONE,
                           lcd_send_cmd,
                           lcd_send_color
                       );

    if (s_display_handle == NULL) {
        return ESP_ERR_NO_MEM;
    }

    lv_display_set_flush_wait_cb(s_display_handle, lcd_flush_wait_cb);
    lv_nv3007_set_gap(s_display_handle, 0, LCD_NV3007_ROW_GAP);
    lv_display_set_rotation(s_display_handle, LCD_DISPLAY_ROTATION);
    lv_display_set_color_format(
        s_display_handle,
        LV_COLOR_FORMAT_RGB565_SWAPPED
    );

#ifdef CONFIG_LCD_DOUBLE_BUFFERING
    lv_display_set_buffers(
        s_display_handle,
        s_lvgl_buffer_1,
        s_lvgl_buffer_2,
        LCD_PARTIAL_BUFFER_SIZE,
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );
#else
    lv_display_set_buffers(
        s_display_handle,
        s_lvgl_buffer_1,
        NULL,
        LCD_PARTIAL_BUFFER_SIZE,
        LV_DISPLAY_RENDER_MODE_PARTIAL
    );
#endif

    return ESP_OK;
}

static esp_err_t lcd_hardware_init(void)
{
    spi_device_interface_config_t display_spi_devcfg = {
        .command_bits     = 8,
        .address_bits     = 0,
        .dummy_bits       = 0,
        .mode             = 0,
        .clock_source     = SPI_CLK_SRC_DEFAULT,
        .duty_cycle_pos   = 128,
        .cs_ena_pretrans  = 0,
        .cs_ena_posttrans = 0,
        .clock_speed_hz   = CONFIG_LCD_SPI_CLOCK_SPEED_HZ,
        .input_delay_ns   = 0,
        .sample_point     = SPI_SAMPLING_POINT_PHASE_0,
        .spics_io_num     = CONFIG_SPI2_CS_GPIO,
        .queue_size       = 7,
        .post_cb          = NULL,
    };

    ESP_RETURN_ON_ERROR(spi_bus_add_device(SPI2_HOST, &display_spi_devcfg, &s_lcd_spi_device), TAG, "Failed to add SPI device");

    gpio_config_t output_gpio_cfg = {
        .pin_bit_mask = (1ULL << CONFIG_LCD_RST_GPIO)
        | (1ULL << CONFIG_LCD_DCX_GPIO)
        | (1ULL << CONFIG_LCD_BACKLIGHT_GPIO),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };

    ESP_RETURN_ON_ERROR(gpio_config(&output_gpio_cfg), TAG, "Failed to configure LCD RST/DCX/BACKLIGHT");

    gpio_set_level(CONFIG_LCD_BACKLIGHT_GPIO, 0); // Turn off backlight for initialization

    gpio_set_level(CONFIG_LCD_RST_GPIO, 1);
    vTaskDelay(pdMS_TO_TICKS(LCD_RESET_PULSE_MS));
    gpio_set_level(CONFIG_LCD_RST_GPIO, 0);
    vTaskDelay(pdMS_TO_TICKS(LCD_RESET_PULSE_MS));
    gpio_set_level(CONFIG_LCD_RST_GPIO, 1);
    vTaskDelay(pdMS_TO_TICKS(LCD_RESET_PULSE_MS));

    return ESP_OK;
}
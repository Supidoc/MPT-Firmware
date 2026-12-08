/************************************************************
 * @file    battery.c
 * @brief   Battery service: periodically polls the fuel gauge and provides the latest measurements
 * @author  dg
 * @date    12 Nov 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "battery.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "battery"

#define BATTERY_READ_ATTEMPTS 3
#define BATTERY_READ_RETRY_DELAY_MS 100

/** StateOfHealth(): the low byte is the percentage, the high byte the status (0 = not valid yet). */
#define BATTERY_SOH_PERCENT_MASK 0x00FFU
#define BATTERY_SOH_STATUS_SHIFT 8
#define BATTERY_SOH_MAX_PERCENT  100U

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void battery_task(void *arg);
static esp_err_t battery_read_measurements(const bq27441_handle_t *bq27441_handle, battery_measurements_t *measurements);
static void battery_read_details(const bq27441_handle_t *bq27441_handle, battery_measurements_t *measurements);
static uint16_t battery_minutes_for(uint32_t capacity_mah, uint32_t current_ma);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/**
 * @brief Single-element mailbox holding the latest battery measurements.
 *        Written with xQueueOverwrite, read with xQueuePeek.
 */
static QueueHandle_t s_battery_mailbox = NULL;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t battery_init(const bq27441_handle_t *bq27441_handle)
{
    ESP_RETURN_ON_FALSE(bq27441_handle != NULL, ESP_ERR_INVALID_ARG, TAG, "bq27441 handle is NULL");
    ESP_RETURN_ON_FALSE(s_battery_mailbox == NULL, ESP_ERR_INVALID_STATE, TAG, "already initialized");

    s_battery_mailbox = xQueueCreate(1, sizeof(battery_measurements_t));
    ESP_RETURN_ON_FALSE(s_battery_mailbox != NULL, ESP_ERR_NO_MEM, TAG, "failed to create battery mailbox");

    BaseType_t task_result = xTaskCreate(
                                 battery_task,
                                 "battery_task",
                                 CONFIG_BATTERY_TASK_STACK_SIZE,
                                 (void *)bq27441_handle,
                                 CONFIG_BATTERY_TASK_PRIORITY,
                                 NULL
                             );
    if (task_result != pdPASS) {
        vQueueDelete(s_battery_mailbox);
        s_battery_mailbox = NULL;
        ESP_LOGE(TAG, "failed to create battery task");
        return ESP_ERR_NO_MEM;
    }

    return ESP_OK;
}

esp_err_t battery_get_measurements(battery_measurements_t *measurements)
{
    ESP_RETURN_ON_FALSE(measurements != NULL, ESP_ERR_INVALID_ARG, TAG, "measurements pointer is invalid");

    if (s_battery_mailbox == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    return xQueuePeek(s_battery_mailbox, measurements, 0) == pdTRUE ? ESP_OK : ESP_ERR_NOT_FOUND;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Task function for the battery task.
 *        Periodically reads the fuel gauge and publishes the result to the mailbox.
 * @param arg The bq27441 handle.
 */
static void battery_task(void *arg)
{
    const bq27441_handle_t *handle = (const bq27441_handle_t *)arg;
    TickType_t next_wakeup = xTaskGetTickCount();

    while (true) {
        battery_measurements_t measurements;
        if (battery_read_measurements(handle, &measurements) == ESP_OK) {
            xQueueOverwrite(s_battery_mailbox, &measurements);
        }
        vTaskDelayUntil(&next_wakeup, pdMS_TO_TICKS(CONFIG_BATTERY_REFRESH_PERIOD_MS));
    }
}

/**
 * @brief Read the fuel gauge (with retries) and derive charging state and time estimates.
 * @param bq27441_handle Handle to the BQ27441 fuel gauge.
 * @param[out] measurements Filled on success.
 * @return ESP_OK on success, or an error code on failure.
 */
static esp_err_t battery_read_measurements(const bq27441_handle_t *bq27441_handle, battery_measurements_t *measurements)
{
    bq27441_measurements_t raw;
    esp_err_t err = ESP_FAIL;

    for (int attempt = 0; attempt < BATTERY_READ_ATTEMPTS; ++attempt) {
        err = bq27441_read_measurements(bq27441_handle, &raw);
        if (err == ESP_OK) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(BATTERY_READ_RETRY_DELAY_MS));
    }

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read battery measurements after retries: %s", esp_err_to_name(err));
        return err;
    }

    *measurements = (battery_measurements_t) {
        .voltage_mv = raw.voltage_mv,
        .average_current_ma = raw.average_current_ma,
        .state_of_charge_percent = raw.state_of_charge_percent,
        .remaining_capacity_mah = raw.remaining_capacity_mah,
        .full_charge_capacity_mah = raw.full_charge_capacity_mah,
    };

    if (raw.average_current_ma < 0) {
        measurements->estimated_time_to_empty_minutes =
            battery_minutes_for(raw.remaining_capacity_mah, (uint32_t)(-raw.average_current_ma));
        measurements->estimated_time_to_empty_valid = true;
    } else if (raw.average_current_ma > 0) {
        uint32_t missing_mah = raw.full_charge_capacity_mah > raw.remaining_capacity_mah
                               ? (uint32_t)(raw.full_charge_capacity_mah - raw.remaining_capacity_mah)
                               : 0U;
        measurements->is_charging = true;
        measurements->estimated_time_to_full_minutes = battery_minutes_for(missing_mah, (uint32_t)raw.average_current_ma);
        measurements->estimated_time_to_full_valid = true;
    }

    battery_read_details(bq27441_handle, measurements);
    return ESP_OK;
}

/**
 * @brief Read the values only shown on the battery page. A failed read only marks that value
 *        invalid; the main measurements are still published.
 * @param bq27441_handle Handle to the BQ27441 fuel gauge.
 * @param[in,out] measurements Gets the values and their validity flags.
 */
static void battery_read_details(const bq27441_handle_t *bq27441_handle, battery_measurements_t *measurements)
{
    esp_err_t err = bq27441_read_temperature(bq27441_handle, &measurements->temperature_dk);
    measurements->temperature_valid = err == ESP_OK;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read temperature: %s", esp_err_to_name(err));
    }

    uint16_t soh = 0;
    err = bq27441_read_state_of_health(bq27441_handle, &soh);
    uint16_t soh_percent = soh & BATTERY_SOH_PERCENT_MASK;
    measurements->state_of_health_valid = err == ESP_OK && (soh >> BATTERY_SOH_STATUS_SHIFT) != 0
                                          && soh_percent <= BATTERY_SOH_MAX_PERCENT;
    measurements->state_of_health_percent = measurements->state_of_health_valid ? (uint8_t)soh_percent : 0;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read state of health: %s", esp_err_to_name(err));
    }

    err = bq27441_read_average_power(bq27441_handle, &measurements->average_power_mw);
    measurements->average_power_valid = err == ESP_OK;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to read average power: %s", esp_err_to_name(err));
    }
}

/**
 * @brief Minutes needed to move capacity_mah at current_ma, saturated to UINT16_MAX.
 */
static uint16_t battery_minutes_for(uint32_t capacity_mah, uint32_t current_ma)
{
    uint32_t minutes = capacity_mah * 60U / current_ma;
    return minutes > UINT16_MAX ? UINT16_MAX : (uint16_t)minutes;
}

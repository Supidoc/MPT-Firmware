/************************************************************
 * @file    battery.h
 * @brief   Battery service: periodically polls the fuel gauge and provides the latest measurements
 * @author  dg
 * @date    12 Nov 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "bq27441.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Structure to hold battery measurements.
 */
typedef struct {
    uint16_t voltage_mv; /**< Battery voltage in millivolts. */
    int16_t average_current_ma; /**< Average battery current in milliamperes. Positive for charging, negative for discharging. */
    uint16_t state_of_charge_percent; /**< Battery state of charge in percent. */
    uint16_t remaining_capacity_mah; /**< Battery remaining capacity in milliampere-hours. */
    uint16_t full_charge_capacity_mah; /**< Battery full charge capacity in milliampere-hours. */
    uint16_t estimated_time_to_empty_minutes; /**< Estimated time to empty in minutes. Valid only if estimated_time_to_empty_valid is true. */
    uint16_t estimated_time_to_full_minutes; /**< Estimated time to full in minutes. Valid only if estimated_time_to_full_valid is true. */
    bool estimated_time_to_empty_valid; /**< True if estimated_time_to_empty_minutes is valid. */
    bool estimated_time_to_full_valid; /**< True if estimated_time_to_full_minutes is valid. */
    bool is_charging; /**< True if the battery is currently charging. */
    uint16_t temperature_dk; /**< Battery temperature in 0.1 K. Valid only if temperature_valid is true. */
    uint8_t state_of_health_percent; /**< Capacity relative to the design capacity in percent. Valid only if state_of_health_valid is true. */
    int16_t average_power_mw; /**< Average power in milliwatts, positive while charging. Valid only if average_power_valid is true. */
    bool temperature_valid; /**< True if temperature_dk was read. */
    bool state_of_health_valid; /**< True if the gauge reported a ready state of health. */
    bool average_power_valid; /**< True if average_power_mw was read. */
} battery_measurements_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Start the battery service, which polls the fuel gauge every CONFIG_BATTERY_REFRESH_PERIOD_MS.
 * @param bq27441_handle Initialized fuel-gauge handle. Must stay valid for the lifetime of the program.
 * @return ESP_OK if successful, otherwise an error code.
 */
esp_err_t battery_init(const bq27441_handle_t *bq27441_handle);

/**
 * @brief Get the latest battery measurements.
 * @param measurements Pointer to the structure to store the measurements.
 * @return ESP_OK if successful, ESP_ERR_NOT_FOUND if no measurement is available yet,
 *         ESP_ERR_INVALID_STATE if the service is not initialized, ESP_ERR_INVALID_ARG if measurements is NULL.
 * @note This function is thread-safe.
 */
esp_err_t battery_get_measurements(battery_measurements_t *measurements);

#ifdef __cplusplus
}
#endif

/************************************************************
 * @file    bq27441.h
 * @brief   Driver for the TI BQ27441-G1 fuel gauge
 * @author  dg
 * @date    10 Nov 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "driver/i2c_master.h"
#include "esp_err.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/
typedef struct {
    i2c_master_dev_handle_t device;
} bq27441_handle_t;

typedef struct {
    uint8_t i2c_address;           /**< 7-bit I2C address. */
    uint32_t i2c_speed_hz;         /**< SCL speed; 0 selects 100 kHz. */
    uint16_t design_capacity_mah;  /**< Battery design capacity, must be > 0. */
    uint16_t terminate_voltage_mv; /**< Minimum system operating voltage. */
    uint16_t taper_current_ma;     /**< Charger termination current, must be > 0. */
} bq27441_config_t;

typedef struct {
    uint16_t voltage_mv;
    int16_t average_current_ma;
    uint16_t state_of_charge_percent;
    uint16_t remaining_capacity_mah;
    uint16_t full_charge_capacity_mah;
} bq27441_measurements_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/
/**
 * @brief Add the fuel gauge to the I2C bus and, after a power-on reset, write the battery parameters.
 * @param bus    I2C master bus the gauge is connected to.
 * @param config Address, bus speed and battery parameters.
 * @param[out] handle Initialized on success.
 * @return ESP_OK on success, otherwise an error code.
 */
esp_err_t bq27441_init(
    i2c_master_bus_handle_t bus,
    const bq27441_config_t *config,
    bq27441_handle_t *handle
);

/** @brief Read battery temperature in units of 0.1 K. */
esp_err_t bq27441_read_temperature(const bq27441_handle_t *handle, uint16_t *temperature_dk);
esp_err_t bq27441_read_voltage(const bq27441_handle_t *handle, uint16_t *voltage_mv);
esp_err_t bq27441_read_nominal_available_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_full_available_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_remaining_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_full_charge_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_average_current(const bq27441_handle_t *handle, int16_t *current_ma);
esp_err_t bq27441_read_standby_current(const bq27441_handle_t *handle, int16_t *current_ma);
esp_err_t bq27441_read_max_load_current(const bq27441_handle_t *handle, int16_t *current_ma);
esp_err_t bq27441_read_average_power(const bq27441_handle_t *handle, int16_t *power_mw);
esp_err_t bq27441_read_state_of_charge(const bq27441_handle_t *handle, uint16_t *state_of_charge_percent);
/** @brief Read the gauge's internal die temperature in units of 0.1 K. */
esp_err_t bq27441_read_internal_temperature(const bq27441_handle_t *handle, uint16_t *temperature_dk);
esp_err_t bq27441_read_state_of_health(const bq27441_handle_t *handle, uint16_t *state_of_health_percent);
esp_err_t bq27441_read_remaining_capacity_unfiltered(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_remaining_capacity_filtered(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_full_charge_capacity_unfiltered(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_full_charge_capacity_filtered(const bq27441_handle_t *handle, uint16_t *capacity_mah);
esp_err_t bq27441_read_state_of_charge_unfiltered(const bq27441_handle_t *handle, uint16_t *state_of_charge_percent);
esp_err_t bq27441_read_measurements(
    const bq27441_handle_t *handle,
    bq27441_measurements_t *measurements
);

#ifdef __cplusplus
}
#endif
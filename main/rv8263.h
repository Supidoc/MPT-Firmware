/************************************************************
 * @file    rv8263.h
 * @brief   Driver for the Micro Crystal RV-8263-C8 real-time clock
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Default 7-bit I2C address of the RV-8263-C8 (fixed by the device). */
#define RV8263_I2C_ADDRESS_DEFAULT 0x51

/***************************
 *     Public Typedefs     *
 ***************************/

typedef struct {
    i2c_master_dev_handle_t device;
} rv8263_handle_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Add the RTC to the I2C bus and check that it responds.
 *        If it doesn't, the bus is cleared (9 clock pulses, as the app manual recommends
 *        because the RTC has no I2C timeout) and the check is retried once.
 * @param bus     I2C master bus the RTC is connected to.
 * @param address 7-bit I2C address, normally RV8263_I2C_ADDRESS_DEFAULT.
 * @param[out] handle Initialized on success.
 * @return ESP_OK on success, otherwise an error code.
 */
esp_err_t rv8263_init(i2c_master_bus_handle_t bus, uint8_t address, rv8263_handle_t *handle);

/**
 * @brief Read the time in a single transaction (the RTC freezes its time registers while read).
 * @param handle RTC handle.
 * @param[out] utc   Time as stored in the RTC (this firmware stores UTC). tm_isdst is 0, tm_yday is not set.
 * @param[out] valid False if the oscillator-stop flag is set, i.e. the time can't be trusted.
 * @return ESP_OK on success, otherwise an I2C error.
 */
esp_err_t rv8263_get_time(const rv8263_handle_t *handle, struct tm *utc, bool *valid);

/**
 * @brief Set the time. The prescaler is stopped while writing, so the first second after this
 *        call is a full second. Also clears the oscillator-stop flag.
 * @param handle RTC handle.
 * @param utc    Time to store; the year must be 2000..2099.
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG for an out-of-range time, otherwise an I2C error.
 */
esp_err_t rv8263_set_time(const rv8263_handle_t *handle, const struct tm *utc);

/**
 * @brief Reset all RTC registers to their power-on defaults (this also clears the time).
 *        Use only when the register contents can't be trusted, e.g. after the oscillator stopped.
 * @param handle RTC handle.
 * @return ESP_OK on success, otherwise an I2C error.
 */
esp_err_t rv8263_software_reset(const rv8263_handle_t *handle);

#ifdef __cplusplus
}
#endif

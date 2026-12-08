/************************************************************
 * @file    i2c.h
 * @brief   I2C master bus setup
 * @author  dg
 * @date    06 Nov 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "driver/i2c_master.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif
/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Create the I2C master bus using the pins from Kconfig.
 * @param[out] bus_handle Receives the handle of the created bus.
 * @return ESP_OK on success, ESP_ERR_INVALID_ARG if bus_handle is NULL, or an error from the I2C driver.
 */
esp_err_t i2c_init(i2c_master_bus_handle_t *bus_handle);

#ifdef __cplusplus
}
#endif
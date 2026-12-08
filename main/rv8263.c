/************************************************************
 * @file    rv8263.c
 * @brief   Driver for the Micro Crystal RV-8263-C8 real-time clock
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "rv8263.h"
#include "esp_check.h"
#include "esp_log.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "rv8263"

#define RV8263_I2C_SPEED_HZ 100000U
#define RV8263_I2C_TIMEOUT_MS 100

/* Registers (app manual 3.1) */
#define RV8263_REG_CONTROL1 0x00U
#define RV8263_REG_SECONDS 0x04U /* 04h..0Ah: seconds, minutes, hours, date, weekday, month, year */
#define RV8263_TIME_REG_COUNT 7

/* Control1 bits / commands */
#define RV8263_CONTROL1_STOP (1U << 5)
#define RV8263_CONTROL1_RUN_24H 0x00U /* clock running, 24 h mode, CAP = 0 */
#define RV8263_CMD_SOFTWARE_RESET 0x58U

/* Time register bits and BCD masks */
#define RV8263_SECONDS_OS (1U << 7) /* oscillator stopped: time not guaranteed */
#define RV8263_MASK_SECONDS 0x7FU
#define RV8263_MASK_MINUTES 0x7FU
#define RV8263_MASK_HOURS_24 0x3FU
#define RV8263_MASK_DATE 0x3FU
#define RV8263_MASK_WEEKDAY 0x07U
#define RV8263_MASK_MONTH 0x1FU

/** The RTC handles leap years for 2000..2099; struct tm counts years from 1900. */
#define RV8263_TM_YEAR_MIN 100
#define RV8263_TM_YEAR_MAX 199

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static esp_err_t rv8263_write_reg(const rv8263_handle_t *handle, uint8_t reg, uint8_t value);
static uint8_t rv8263_bcd_to_bin(uint8_t bcd);
static uint8_t rv8263_bin_to_bcd(uint8_t bin);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t rv8263_init(i2c_master_bus_handle_t bus, uint8_t address, rv8263_handle_t *handle)
{
    if (bus == NULL || handle == NULL || address > 0x7FU) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = i2c_master_probe(bus, address, RV8263_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        // The RTC has no bus timeout and may hold SDA low after an interrupted transfer
        ESP_LOGW(TAG, "No response (%s), clearing the I2C bus", esp_err_to_name(err));
        ESP_RETURN_ON_ERROR(i2c_master_bus_reset(bus), TAG, "I2C bus reset failed");
        ESP_RETURN_ON_ERROR(i2c_master_probe(bus, address, RV8263_I2C_TIMEOUT_MS), TAG, "RTC not found at 0x%02X", address);
    }

    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = address,
        .scl_speed_hz = RV8263_I2C_SPEED_HZ,
    };

    handle->device = NULL;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &device_config, &handle->device), TAG, "Failed to add RTC I2C device");

    return ESP_OK;
}

esp_err_t rv8263_get_time(const rv8263_handle_t *handle, struct tm *utc, bool *valid)
{
    if (handle == NULL || handle->device == NULL || utc == NULL || valid == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    // One transaction: the RTC freezes the time registers for its duration
    uint8_t reg = RV8263_REG_SECONDS;
    uint8_t raw[RV8263_TIME_REG_COUNT];
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(handle->device, &reg, sizeof(reg), raw, sizeof(raw), RV8263_I2C_TIMEOUT_MS),
                        TAG, "Failed to read time");

    *valid = (raw[0] & RV8263_SECONDS_OS) == 0;
    *utc = (struct tm) {
        .tm_sec = rv8263_bcd_to_bin(raw[0] & RV8263_MASK_SECONDS),
        .tm_min = rv8263_bcd_to_bin(raw[1] & RV8263_MASK_MINUTES),
        .tm_hour = rv8263_bcd_to_bin(raw[2] & RV8263_MASK_HOURS_24),
        .tm_mday = rv8263_bcd_to_bin(raw[3] & RV8263_MASK_DATE),
        .tm_wday = raw[4] & RV8263_MASK_WEEKDAY,
        .tm_mon = rv8263_bcd_to_bin(raw[5] & RV8263_MASK_MONTH) - 1,
        .tm_year = RV8263_TM_YEAR_MIN + rv8263_bcd_to_bin(raw[6]),
        .tm_isdst = 0,
    };

    return ESP_OK;
}

esp_err_t rv8263_set_time(const rv8263_handle_t *handle, const struct tm *utc)
{
    if (handle == NULL || handle->device == NULL || utc == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (utc->tm_year < RV8263_TM_YEAR_MIN || utc->tm_year > RV8263_TM_YEAR_MAX
            || utc->tm_mon < 0 || utc->tm_mon > 11 || utc->tm_mday < 1 || utc->tm_mday > 31
            || utc->tm_hour < 0 || utc->tm_hour > 23 || utc->tm_min < 0 || utc->tm_min > 59
            || utc->tm_sec < 0 || utc->tm_sec > 59 || utc->tm_wday < 0 || utc->tm_wday > 6) {
        return ESP_ERR_INVALID_ARG;
    }

    // Hold the prescaler in reset so the new time starts on a full second
    ESP_RETURN_ON_ERROR(rv8263_write_reg(handle, RV8263_REG_CONTROL1, RV8263_CONTROL1_STOP), TAG, "Failed to stop clock");

    // All time registers in one write; seconds is written with OS = 0, which clears the flag
    uint8_t data[1 + RV8263_TIME_REG_COUNT] = {
        RV8263_REG_SECONDS,
        rv8263_bin_to_bcd((uint8_t)utc->tm_sec),
        rv8263_bin_to_bcd((uint8_t)utc->tm_min),
        rv8263_bin_to_bcd((uint8_t)utc->tm_hour),
        rv8263_bin_to_bcd((uint8_t)utc->tm_mday),
        (uint8_t)utc->tm_wday,
        rv8263_bin_to_bcd((uint8_t)(utc->tm_mon + 1)),
        rv8263_bin_to_bcd((uint8_t)(utc->tm_year - RV8263_TM_YEAR_MIN)),
    };
    esp_err_t err = i2c_master_transmit(handle->device, data, sizeof(data), RV8263_I2C_TIMEOUT_MS);

    // Restart the clock even if the time write failed, so it never stays stopped
    esp_err_t run_err = rv8263_write_reg(handle, RV8263_REG_CONTROL1, RV8263_CONTROL1_RUN_24H);
    ESP_RETURN_ON_ERROR(err, TAG, "Failed to write time");
    ESP_RETURN_ON_ERROR(run_err, TAG, "Failed to restart clock");

    return ESP_OK;
}

esp_err_t rv8263_software_reset(const rv8263_handle_t *handle)
{
    if (handle == NULL || handle->device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return rv8263_write_reg(handle, RV8263_REG_CONTROL1, RV8263_CMD_SOFTWARE_RESET);
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static esp_err_t rv8263_write_reg(const rv8263_handle_t *handle, uint8_t reg, uint8_t value)
{
    uint8_t data[2] = { reg, value };
    return i2c_master_transmit(handle->device, data, sizeof(data), RV8263_I2C_TIMEOUT_MS);
}

static uint8_t rv8263_bcd_to_bin(uint8_t bcd)
{
    return (uint8_t)((bcd >> 4) * 10U + (bcd & 0x0FU));
}

static uint8_t rv8263_bin_to_bcd(uint8_t bin)
{
    return (uint8_t)(((bin / 10U) << 4) | (bin % 10U));
}

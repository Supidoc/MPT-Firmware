/************************************************************
 * @file    bq27441.c
 * @brief   Driver for the TI BQ27441-G1 fuel gauge
 * @author  dg
 * @date    10 Nov 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "bq27441.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define TAG "bq27441"

#define BQ27441_DEFAULT_I2C_SPEED_HZ 100000U
#define BQ27441_I2C_TIMEOUT_MS 200

/** @brief Nominal cell voltage in tenths of a volt, used to derive design energy from design capacity. */
#define BQ27441_NOMINAL_VOLTAGE_DV 37U

/* Standard commands (low byte address of each 16-bit register) */
#define BQ27441_CMD_CONTROL 0x00U
#define BQ27441_CMD_TEMPERATURE 0x02U
#define BQ27441_CMD_VOLTAGE 0x04U
#define BQ27441_CMD_FLAGS 0x06U
#define BQ27441_CMD_NOMINAL_AVAILABLE_CAPACITY 0x08U
#define BQ27441_CMD_FULL_AVAILABLE_CAPACITY 0x0AU
#define BQ27441_CMD_REMAINING_CAPACITY 0x0CU
#define BQ27441_CMD_FULL_CHARGE_CAPACITY 0x0EU
#define BQ27441_CMD_AVERAGE_CURRENT 0x10U
#define BQ27441_CMD_STANDBY_CURRENT 0x12U
#define BQ27441_CMD_MAX_LOAD_CURRENT 0x14U
#define BQ27441_CMD_AVERAGE_POWER 0x18U
#define BQ27441_CMD_STATE_OF_CHARGE 0x1CU
#define BQ27441_CMD_INTERNAL_TEMPERATURE 0x1EU
#define BQ27441_CMD_STATE_OF_HEALTH 0x20U
#define BQ27441_CMD_REMAINING_CAPACITY_UNFILTERED 0x28U
#define BQ27441_CMD_REMAINING_CAPACITY_FILTERED 0x2AU
#define BQ27441_CMD_FULL_CHARGE_CAPACITY_UNFILTERED 0x2CU
#define BQ27441_CMD_FULL_CHARGE_CAPACITY_FILTERED 0x2EU
#define BQ27441_CMD_STATE_OF_CHARGE_UNFILTERED 0x30U

/* Extended data commands */
#define BQ27441_CMD_DATA_CLASS 0x3EU
#define BQ27441_CMD_DATA_BLOCK 0x3FU
#define BQ27441_CMD_BLOCK_DATA_CHECKSUM 0x60U
#define BQ27441_CMD_BLOCK_DATA_CONTROL 0x61U

/* Control() subcommands */
#define BQ27441_KEY_UNSEAL 0x8000U
#define BQ27441_KEY_SEAL 0x0020U
#define BQ27441_KEY_SET_CFGUPDATE 0x0013U
#define BQ27441_CMD_EXIT_CFGUPDATE 0x0042U

/* Flags() low byte bits */
#define BQ27441_FLAG_CFGUPMODE (1U << 4) /**< Device is in CONFIG UPDATE mode. */
#define BQ27441_FLAG_ITPOR (1U << 5)     /**< Device was reset; RAM config must be reloaded. */

/* State subclass (82), block 0 */
#define BQ27441_CLASS_STATE 0x52U
#define BQ27441_CLASS_BLOCK_0 0x00U

/* Big-endian parameter addresses inside the block data buffer (MSB first, LSB at +1) */
#define BQ27441_OFFSET_DESIGN_CAPACITY 0x4AU
#define BQ27441_OFFSET_DESIGN_ENERGY 0x4CU
#define BQ27441_OFFSET_TERMINATE_VOLTAGE 0x50U
#define BQ27441_OFFSET_TAPER_RATE 0x5BU

#define BQ27441_CFGUPDATE_POLL_ATTEMPTS 10
#define BQ27441_CFGUPDATE_POLL_DELAY_MS 200

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static esp_err_t bq27441_read_one_byte(const bq27441_handle_t *handle, uint8_t command, uint8_t *value);
static esp_err_t bq27441_read_two_byte(const bq27441_handle_t *handle, uint8_t command, uint16_t *value);
static esp_err_t bq27441_write_one_byte(const bq27441_handle_t *handle, uint8_t command, uint8_t value);
static esp_err_t bq27441_write_two_byte(const bq27441_handle_t *handle, uint8_t command, uint16_t value);
static esp_err_t bq27441_wait_for_cfgupdate(const bq27441_handle_t *handle, bool expected);
static esp_err_t bq27441_enter_cfgupdate(const bq27441_handle_t *handle);
static esp_err_t bq27441_exit_cfgupdate(const bq27441_handle_t *handle);
static esp_err_t bq27441_update_state_param(const bq27441_handle_t *handle, uint8_t offset, uint16_t value);
static esp_err_t bq27441_write_battery_parameters(const bq27441_handle_t *handle, const bq27441_config_t *config);

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

esp_err_t bq27441_init(
    i2c_master_bus_handle_t bus,
    const bq27441_config_t *config,
    bq27441_handle_t *handle)
{
    if (bus == NULL || config == NULL || handle == NULL || config->i2c_address > 0x7FU
            || config->design_capacity_mah == 0 || config->taper_current_ma == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = config->i2c_address,
        .scl_speed_hz = config->i2c_speed_hz == 0 ? BQ27441_DEFAULT_I2C_SPEED_HZ : config->i2c_speed_hz,
    };

    handle->device = NULL;
    ESP_RETURN_ON_ERROR(i2c_master_bus_add_device(bus, &device_config, &handle->device),
                        TAG, "Failed to add BQ27441 I2C device");

    i2c_master_bus_wait_all_done(bus, pdMS_TO_TICKS(100));

    uint8_t flags = 0;
    esp_err_t err = bq27441_read_one_byte(handle, BQ27441_CMD_FLAGS, &flags);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read BQ27441 flags");
        goto fail;
    }

    // After a reset / POR the RAM configuration is back to defaults and must be rewritten
    if (flags & BQ27441_FLAG_ITPOR) {
        err = bq27441_write_battery_parameters(handle, config);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to write battery parameters");
            goto fail;
        }
    }

    return ESP_OK;

fail:
    i2c_master_bus_rm_device(handle->device);
    handle->device = NULL;
    return err;
}

esp_err_t bq27441_read_measurements(
    const bq27441_handle_t *handle,
    bq27441_measurements_t *measurements)
{
    if (handle == NULL || handle->device == NULL || measurements == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_RETURN_ON_ERROR(bq27441_read_voltage(handle, &measurements->voltage_mv), TAG, "Failed to read voltage");
    ESP_RETURN_ON_ERROR(bq27441_read_average_current(handle, &measurements->average_current_ma), TAG, "Failed to read average current");
    ESP_RETURN_ON_ERROR(bq27441_read_state_of_charge(handle, &measurements->state_of_charge_percent), TAG, "Failed to read state of charge");
    ESP_RETURN_ON_ERROR(bq27441_read_remaining_capacity(handle, &measurements->remaining_capacity_mah), TAG, "Failed to read remaining capacity");
    ESP_RETURN_ON_ERROR(bq27441_read_full_charge_capacity(handle, &measurements->full_charge_capacity_mah), TAG, "Failed to read full charge capacity");

    return ESP_OK;
}

esp_err_t bq27441_read_temperature(const bq27441_handle_t *handle, uint16_t *temperature_dk)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_TEMPERATURE, temperature_dk);
}

esp_err_t bq27441_read_voltage(const bq27441_handle_t *handle, uint16_t *voltage_mv)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_VOLTAGE, voltage_mv);
}

esp_err_t bq27441_read_nominal_available_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_NOMINAL_AVAILABLE_CAPACITY, capacity_mah);
}

esp_err_t bq27441_read_full_available_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_FULL_AVAILABLE_CAPACITY, capacity_mah);
}

esp_err_t bq27441_read_remaining_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_REMAINING_CAPACITY, capacity_mah);
}

esp_err_t bq27441_read_full_charge_capacity(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_FULL_CHARGE_CAPACITY, capacity_mah);
}

esp_err_t bq27441_read_average_current(const bq27441_handle_t *handle, int16_t *current_ma)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_AVERAGE_CURRENT, (uint16_t *)current_ma);
}

esp_err_t bq27441_read_standby_current(const bq27441_handle_t *handle, int16_t *current_ma)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_STANDBY_CURRENT, (uint16_t *)current_ma);
}

esp_err_t bq27441_read_max_load_current(const bq27441_handle_t *handle, int16_t *current_ma)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_MAX_LOAD_CURRENT, (uint16_t *)current_ma);
}

esp_err_t bq27441_read_average_power(const bq27441_handle_t *handle, int16_t *power_mw)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_AVERAGE_POWER, (uint16_t *)power_mw);
}

esp_err_t bq27441_read_state_of_charge(const bq27441_handle_t *handle, uint16_t *state_of_charge_percent)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_STATE_OF_CHARGE, state_of_charge_percent);
}

esp_err_t bq27441_read_internal_temperature(const bq27441_handle_t *handle, uint16_t *temperature_dk)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_INTERNAL_TEMPERATURE, temperature_dk);
}

esp_err_t bq27441_read_state_of_health(const bq27441_handle_t *handle, uint16_t *state_of_health_percent)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_STATE_OF_HEALTH, state_of_health_percent);
}

esp_err_t bq27441_read_remaining_capacity_unfiltered(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_REMAINING_CAPACITY_UNFILTERED, capacity_mah);
}

esp_err_t bq27441_read_remaining_capacity_filtered(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_REMAINING_CAPACITY_FILTERED, capacity_mah);
}

esp_err_t bq27441_read_full_charge_capacity_unfiltered(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_FULL_CHARGE_CAPACITY_UNFILTERED, capacity_mah);
}

esp_err_t bq27441_read_full_charge_capacity_filtered(const bq27441_handle_t *handle, uint16_t *capacity_mah)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_FULL_CHARGE_CAPACITY_FILTERED, capacity_mah);
}

esp_err_t bq27441_read_state_of_charge_unfiltered(const bq27441_handle_t *handle, uint16_t *state_of_charge_percent)
{
    return bq27441_read_two_byte(handle, BQ27441_CMD_STATE_OF_CHARGE_UNFILTERED, state_of_charge_percent);
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static esp_err_t bq27441_read_one_byte(const bq27441_handle_t *handle, uint8_t command, uint8_t *value)
{
    if (handle == NULL || handle->device == NULL || value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    return i2c_master_transmit_receive(handle->device, &command, sizeof(command),
                                       value, sizeof(*value), BQ27441_I2C_TIMEOUT_MS);
}

static esp_err_t bq27441_read_two_byte(const bq27441_handle_t *handle, uint8_t command, uint16_t *value)
{
    if (handle == NULL || handle->device == NULL || value == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[2];
    esp_err_t err = i2c_master_transmit_receive(handle->device, &command, sizeof(command),
                                                data, sizeof(data), BQ27441_I2C_TIMEOUT_MS);
    if (err != ESP_OK) {
        return err;
    }

    *value = (uint16_t)((data[1] << 8) | data[0]);
    return ESP_OK;
}

static esp_err_t bq27441_write_one_byte(const bq27441_handle_t *handle, uint8_t command, uint8_t value)
{
    if (handle == NULL || handle->device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[2] = { command, value };
    return i2c_master_transmit(handle->device, data, sizeof(data), BQ27441_I2C_TIMEOUT_MS);
}

static esp_err_t bq27441_write_two_byte(const bq27441_handle_t *handle, uint8_t command, uint16_t value)
{
    if (handle == NULL || handle->device == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t data[3] = { command, (uint8_t)(value & 0xFF), (uint8_t)(value >> 8) };
    return i2c_master_transmit(handle->device, data, sizeof(data), BQ27441_I2C_TIMEOUT_MS);
}

/**
 * @brief Poll the CFGUPMODE flag until it matches the expected state.
 * @param handle   Fuel-gauge handle.
 * @param expected true to wait for CONFIG UPDATE mode to be entered, false to wait for it to be left.
 * @return ESP_OK when the flag matches, ESP_ERR_TIMEOUT otherwise, or an I2C error.
 */
static esp_err_t bq27441_wait_for_cfgupdate(const bq27441_handle_t *handle, bool expected)
{
    for (int i = 0; i < BQ27441_CFGUPDATE_POLL_ATTEMPTS; i++) {
        uint8_t flags = 0;
        ESP_RETURN_ON_ERROR(bq27441_read_one_byte(handle, BQ27441_CMD_FLAGS, &flags), TAG, "Failed to read flags");
        if (((flags & BQ27441_FLAG_CFGUPMODE) != 0) == expected) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(BQ27441_CFGUPDATE_POLL_DELAY_MS));
    }

    return ESP_ERR_TIMEOUT;
}

static esp_err_t bq27441_enter_cfgupdate(const bq27441_handle_t *handle)
{
    // Unseal requires the key to be written twice
    ESP_RETURN_ON_ERROR(bq27441_write_two_byte(handle, BQ27441_CMD_CONTROL, BQ27441_KEY_UNSEAL), TAG, "Failed to unseal the device");
    ESP_RETURN_ON_ERROR(bq27441_write_two_byte(handle, BQ27441_CMD_CONTROL, BQ27441_KEY_UNSEAL), TAG, "Failed to unseal the device");

    ESP_RETURN_ON_ERROR(bq27441_write_two_byte(handle, BQ27441_CMD_CONTROL, BQ27441_KEY_SET_CFGUPDATE), TAG, "Failed to request configuration update mode");
    ESP_RETURN_ON_ERROR(bq27441_wait_for_cfgupdate(handle, true), TAG, "Failed to enter configuration update mode");

    // Enable block data memory access
    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, BQ27441_CMD_BLOCK_DATA_CONTROL, 0x00), TAG, "Failed to enable block data memory access");
    return ESP_OK;
}

static esp_err_t bq27441_exit_cfgupdate(const bq27441_handle_t *handle)
{
    ESP_RETURN_ON_ERROR(bq27441_write_two_byte(handle, BQ27441_CMD_CONTROL, BQ27441_CMD_EXIT_CFGUPDATE), TAG, "Failed to request exit of configuration update mode");
    ESP_RETURN_ON_ERROR(bq27441_wait_for_cfgupdate(handle, false), TAG, "Failed to exit configuration update mode");

    ESP_RETURN_ON_ERROR(bq27441_write_two_byte(handle, BQ27441_CMD_CONTROL, BQ27441_KEY_SEAL), TAG, "Failed to seal the device");
    return ESP_OK;
}

/**
 * @brief Write one 16-bit big-endian parameter of the State subclass and update the block checksum.
 *        The write is skipped if the parameter already holds the requested value.
 * @param handle Fuel-gauge handle; the device must be in CONFIG UPDATE mode.
 * @param offset Block data address of the parameter's MSB (LSB is at offset + 1).
 * @param value  New parameter value.
 */
static esp_err_t bq27441_update_state_param(const bq27441_handle_t *handle, uint8_t offset, uint16_t value)
{
    // Select the data class and block
    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, BQ27441_CMD_DATA_CLASS, BQ27441_CLASS_STATE), TAG, "Failed to write data class");
    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, BQ27441_CMD_DATA_BLOCK, BQ27441_CLASS_BLOCK_0), TAG, "Failed to write data block");

    uint8_t old_checksum, old_msb, old_lsb;
    ESP_RETURN_ON_ERROR(bq27441_read_one_byte(handle, BQ27441_CMD_BLOCK_DATA_CHECKSUM, &old_checksum), TAG, "Failed to read block data checksum");
    ESP_RETURN_ON_ERROR(bq27441_read_one_byte(handle, offset, &old_msb), TAG, "Failed to read parameter MSB at 0x%02X", offset);
    ESP_RETURN_ON_ERROR(bq27441_read_one_byte(handle, offset + 1, &old_lsb), TAG, "Failed to read parameter LSB at 0x%02X", offset);

    uint8_t new_msb = (uint8_t)(value >> 8);
    uint8_t new_lsb = (uint8_t)(value & 0xFF);
    if (old_msb == new_msb && old_lsb == new_lsb) {
        return ESP_OK;
    }

    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, offset, new_msb), TAG, "Failed to write parameter MSB at 0x%02X", offset);
    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, offset + 1, new_lsb), TAG, "Failed to write parameter LSB at 0x%02X", offset);

    // Checksum is 255 - (sum of block bytes); swap the old bytes for the new ones
    uint8_t sum_without_param = (uint8_t)(255U - old_checksum - old_msb - old_lsb);
    uint8_t new_checksum = (uint8_t)(255U - (uint8_t)(sum_without_param + new_msb + new_lsb));
    ESP_RETURN_ON_ERROR(bq27441_write_one_byte(handle, BQ27441_CMD_BLOCK_DATA_CHECKSUM, new_checksum), TAG, "Failed to write new checksum");

    return ESP_OK;
}

static esp_err_t bq27441_write_battery_parameters(const bq27441_handle_t *handle, const bq27441_config_t *config)
{
    uint16_t design_energy_mwh = (uint16_t)((uint32_t)config->design_capacity_mah * BQ27441_NOMINAL_VOLTAGE_DV / 10U);
    // Taper rate is in units of 0.1 h: design capacity / (0.1 * taper current)
    uint16_t taper_rate = (uint16_t)((uint32_t)config->design_capacity_mah * 10U / config->taper_current_ma);

    ESP_RETURN_ON_ERROR(bq27441_enter_cfgupdate(handle), TAG, "Failed to enter block data write mode");
    ESP_RETURN_ON_ERROR(bq27441_update_state_param(handle, BQ27441_OFFSET_DESIGN_CAPACITY, config->design_capacity_mah), TAG, "Failed to write design capacity");
    ESP_RETURN_ON_ERROR(bq27441_update_state_param(handle, BQ27441_OFFSET_DESIGN_ENERGY, design_energy_mwh), TAG, "Failed to write design energy");
    ESP_RETURN_ON_ERROR(bq27441_update_state_param(handle, BQ27441_OFFSET_TERMINATE_VOLTAGE, config->terminate_voltage_mv), TAG, "Failed to write terminate voltage");
    ESP_RETURN_ON_ERROR(bq27441_update_state_param(handle, BQ27441_OFFSET_TAPER_RATE, taper_rate), TAG, "Failed to write taper rate");
    ESP_RETURN_ON_ERROR(bq27441_exit_cfgupdate(handle), TAG, "Failed to exit block data write mode");

    ESP_LOGI(TAG, "Successfully updated battery parameters");
    return ESP_OK;
}

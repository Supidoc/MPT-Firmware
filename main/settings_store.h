/************************************************************
 * @file    settings_store.h
 * @brief   Persists user settings (integers by key) in NVS, written immediately
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Open the "settings" NVS namespace. Never erases flash: if the NVS partition was not
 *        initialized yet it is initialized here, but a partition that needs erasing is an error
 *        (counter_store_init() handles that case, so call it first).
 * @return ESP_OK on success, otherwise an error from NVS or ESP_ERR_NO_MEM.
 */
esp_err_t settings_store_init(void);

/**
 * @brief Read a setting. Thread-safe.
 * @param key NVS key (at most 15 characters).
 * @param def Value returned if the key is not stored, cannot be read, or the store is not initialized.
 * @return The stored value or def.
 */
int32_t settings_store_get_int(const char *key, int32_t def);

/**
 * @brief Write a setting and commit it to flash right away. Unchanged values are not rewritten.
 *        Thread-safe, but needs a task with enough stack for NVS writes (not the FreeRTOS timer task).
 * @param key   NVS key (at most 15 characters).
 * @param value Value to store.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE before settings_store_init(), or an NVS error.
 */
esp_err_t settings_store_set_int(const char *key, int32_t value);

/**
 * @brief Erase the whole "settings" namespace for a factory reset. Further writes are refused
 *        (ESP_ERR_INVALID_STATE) until the next boot, so nothing is stored again before the
 *        restart; reads return their defaults. Thread-safe.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE before settings_store_init(), or an NVS error.
 */
esp_err_t settings_store_erase_all(void);

#ifdef __cplusplus
}
#endif

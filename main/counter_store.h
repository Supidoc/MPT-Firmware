/************************************************************
 * @file    counter_store.h
 * @brief   Persists counter values in NVS with debounced writes
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Number of counter slots that can be stored. */
#define COUNTER_STORE_MAX_COUNTERS 3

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
 * @brief Initialize NVS flash and open the counter namespace.
 *        Erases the NVS partition if it is full or was written by a newer NVS version.
 * @return ESP_OK on success, otherwise an error code.
 */
esp_err_t counter_store_init(void);

/**
 * @brief Load a stored counter value.
 * @param index Counter slot, < COUNTER_STORE_MAX_COUNTERS.
 * @param[out] value Receives the stored value.
 * @return true if a value was stored, false if not (or on error).
 */
bool counter_store_load(size_t index, int32_t *value);

/**
 * @brief Schedule a counter value to be written. Writes are delayed until the value has been
 *        stable for a short time, so rapid changes cause a single flash write. Thread-safe.
 * @param index Counter slot, < COUNTER_STORE_MAX_COUNTERS; other values are ignored.
 * @param value Value to store.
 */
void counter_store_save(size_t index, int32_t value);

/**
 * @brief Write all pending values to flash now. Thread-safe.
 */
void counter_store_flush(void);

#ifdef __cplusplus
}
#endif

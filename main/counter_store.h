/************************************************************
 * @file    counter_store.h
 * @brief   Persists the counter list (ids and names) and the counter values in NVS.
 *          Values are written debounced, list changes immediately.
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

/** Maximum number of counters; ids are 0 .. COUNTER_STORE_MAX_COUNTERS - 1. */
#define COUNTER_STORE_MAX_COUNTERS 8

/** Maximum counter name length in bytes, without the terminator. */
#define COUNTER_NAME_MAX 12

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief One entry of the counter list.
 */
typedef struct {
    uint8_t id;                         /**< Stable id, also selects the value key "cnt<id>". */
    char name[COUNTER_NAME_MAX + 1];    /**< NUL-terminated, never empty. */
} counter_store_info_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Initialize NVS flash, open the counter namespace and load the counter list.
 *        Erases the NVS partition if it is full or was written by a newer NVS version.
 *        Without a stored list (first boot, or firmware that only had fixed counters), creates
 *        "Counter 1".."Counter 3" with ids 0..2, which keeps the values stored in cnt0..cnt2.
 * @return ESP_OK on success, otherwise an error code.
 */
esp_err_t counter_store_init(void);

/**
 * @brief Copy the counter list in display order. Thread-safe.
 * @param[out] out Receives up to max entries.
 * @param max      Capacity of out.
 * @return Number of entries written (0 is a valid state).
 */
size_t counter_store_get_list(counter_store_info_t *out, size_t max);

/**
 * @brief Append a counter with the lowest free id and a value of 0. Written to flash immediately.
 *        Thread-safe.
 * @param name    Counter name; truncated to COUNTER_NAME_MAX bytes, must not be empty.
 * @param[out] id Receives the new id; may be NULL.
 * @return false if the list is full, the name is empty or the write failed.
 */
bool counter_store_add(const char *name, uint8_t *id);

/**
 * @brief Rename a counter. Written to flash immediately. Thread-safe.
 * @param id   Counter id.
 * @param name New name; truncated to COUNTER_NAME_MAX bytes, must not be empty.
 * @return false if the id is unknown, the name is empty or the write failed.
 */
bool counter_store_rename(uint8_t id, const char *name);

/**
 * @brief Remove a counter from the list and erase its stored value. Written to flash immediately.
 *        The id becomes free for counter_store_add(). Thread-safe.
 * @param id Counter id.
 * @return false if the id is unknown or the write failed.
 */
bool counter_store_delete(uint8_t id);

/**
 * @brief Load a stored counter value.
 * @param id         Counter id.
 * @param[out] value Receives the stored value.
 * @return true if the counter exists and a value was stored, false if not (or on error).
 */
bool counter_store_load(uint8_t id, int32_t *value);

/**
 * @brief Schedule a counter value to be written. Writes are delayed until the value has been
 *        stable for a short time, so rapid changes cause a single flash write. Thread-safe.
 * @param id    Counter id; unknown ids are ignored.
 * @param value Value to store.
 */
void counter_store_save(uint8_t id, int32_t value);

/**
 * @brief Write all pending values to flash now. Thread-safe.
 */
void counter_store_flush(void);

/**
 * @brief Erase the whole "counters" namespace (list and values) for a factory reset. Pending
 *        values are dropped and nothing is written any more until the next boot, which then
 *        creates the default counters as on a first boot. Thread-safe.
 * @return ESP_OK on success, ESP_ERR_INVALID_STATE before counter_store_init(), or an NVS error.
 */
esp_err_t counter_store_erase_all(void);

#ifdef __cplusplus
}
#endif

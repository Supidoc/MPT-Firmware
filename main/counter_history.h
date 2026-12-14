/************************************************************
 * @file    counter_history.h
 * @brief   Per-counter history of counts in tiered time buckets (minutes, hours, days), kept in
 *          RAM and saved periodically to the "history" NVS partition
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stddef.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "counter_store.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Bucket count of each tier. The tiers are independent rings: every count goes into all three. */
#define COUNTER_HISTORY_MINUTES 60 /**< Last hour, one bucket per minute. */
#define COUNTER_HISTORY_HOURS   48 /**< Last two days, one bucket per hour. */
#define COUNTER_HISTORY_DAYS    366 /**< Last year, one bucket per local calendar day. */

/** Most buckets counter_history_get() returns (the Hour range). */
#define COUNTER_HISTORY_MAX_POINTS COUNTER_HISTORY_MINUTES

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief What counter_history_get() returns, oldest bucket first, the current one last.
 */
typedef enum {
    COUNTER_HISTORY_RANGE_HOUR,  /**< 60 minute buckets. */
    COUNTER_HISTORY_RANGE_DAY,   /**< 24 hour buckets. */
    COUNTER_HISTORY_RANGE_WEEK,  /**< 7 day buckets. */
    COUNTER_HISTORY_RANGE_MONTH, /**< 30 day buckets. */
    COUNTER_HISTORY_RANGE_YEAR,  /**< 12 calendar months, each the sum of its day buckets. */
    COUNTER_HISTORY_RANGE_COUNT,
} counter_history_range_t;

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Initialize the "history" NVS partition (erasing it if it is full or from a newer NVS
 *        version), load the stored history of every counter id and start the periodic save
 *        (every CONFIG_COUNTER_HISTORY_SAVE_MIN minutes).
 *        If the partition cannot be used (e.g. an old partition table without it), the history
 *        still works in RAM, it just is not saved.
 * @return ESP_OK on success; ESP_ERR_NO_MEM; or an NVS error (history in RAM only).
 */
esp_err_t counter_history_init(void);

/**
 * @brief Add a net change to the current bucket of every tier: +1 per count, -1 per correction.
 *        Uses time(): call it only while the clock is valid. Buckets older than "now" are
 *        rotated out first; if the clock went backwards, the newest buckets are kept and the
 *        delta goes into them. Saved with the next periodic save or counter_history_flush().
 *        Thread-safe.
 * @param id    Counter id (0 .. COUNTER_STORE_MAX_COUNTERS - 1); others are ignored.
 * @param delta Net change.
 */
void counter_history_record(uint8_t id, int32_t delta);

/**
 * @brief Get the buckets of a range up to now, oldest first and the current one last. Thread-safe.
 * @param id                      Counter id.
 * @param range                   Which buckets.
 * @param[out] out                Receives the bucket values (net changes).
 * @param max                     Capacity of out; if smaller than the range, the newest buckets
 *                                are returned.
 * @param[out] first_bucket_start Start time of out[0]; may be NULL.
 * @return Number of buckets written; 0 for an unknown id or range.
 */
size_t counter_history_get(uint8_t id, counter_history_range_t range, int32_t *out, size_t max,
                           time_t *first_bucket_start);

/**
 * @brief Erase the history of a counter, in RAM and in flash (e.g. when it is deleted, so that a
 *        reused id starts clean). Thread-safe.
 * @return ESP_OK, ESP_ERR_INVALID_ARG for an unknown id, ESP_ERR_INVALID_STATE before
 *         counter_history_init(), or an NVS error.
 */
esp_err_t counter_history_clear(uint8_t id);

/**
 * @brief Erase the history of all counters for a factory reset. Nothing is saved any more until
 *        the next boot. Thread-safe.
 * @return ESP_OK, ESP_ERR_INVALID_STATE before counter_history_init(), or an NVS error.
 */
esp_err_t counter_history_erase_all(void);

/**
 * @brief Save the history of every counter that changed since the last save, now. Thread-safe.
 */
void counter_history_flush(void);

#ifdef __cplusplus
}
#endif

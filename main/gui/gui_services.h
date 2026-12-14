/************************************************************
 * @file    gui_services.h
 * @brief   Callbacks through which the GUI reaches the firmware's services.
 *          Keeps main/gui/ free of ESP-IDF headers so it also builds in the LVGL live preview.
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Maximum number of counters the main screen shows. */
#define GUI_COUNTER_MAX 8

/** Maximum counter name length in bytes, without the terminator. */
#define GUI_COUNTER_NAME_MAX 12

/** Most buckets gui_history_service_t.get() returns (the Hour range). */
#define GUI_HISTORY_MAX_POINTS 60

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief One counter of the stored list.
 */
typedef struct {
    uint8_t id;                          /**< Stable id that load/save/rename/remove take. */
    char name[GUI_COUNTER_NAME_MAX + 1]; /**< NUL-terminated, never empty. */
} gui_counter_info_t;

/**
 * @brief Persistence callbacks for the counter list and values. Called from the LVGL task.
 *        Names are truncated to GUI_COUNTER_NAME_MAX bytes; empty names are refused.
 */
typedef struct {
    size_t (*list)(gui_counter_info_t *out, size_t max); /**< Copy the list in display order; return the count. */
    bool (*add)(const char *name, uint8_t *id);          /**< Append a counter (value 0); false when full. */
    bool (*rename)(uint8_t id, const char *name);        /**< false if the id is unknown. */
    bool (*remove)(uint8_t id);                          /**< Delete a counter and its value. */
    bool (*load)(uint8_t id, int32_t *value);            /**< Return false if no value is stored. */
    void (*save)(uint8_t id, int32_t value);             /**< Called on every change; may be debounced. */
    void (*flush)(void);                                 /**< Write pending values now; may be NULL. */
} gui_counter_store_t;

/**
 * @brief Ranges of a counter's history.
 */
typedef enum {
    GUI_HISTORY_RANGE_HOUR,  /**< Last 60 minutes, one bucket per minute. */
    GUI_HISTORY_RANGE_DAY,   /**< Last 24 hours, one bucket per hour. */
    GUI_HISTORY_RANGE_WEEK,  /**< Last 7 days, one bucket per day. */
    GUI_HISTORY_RANGE_MONTH, /**< Last 30 days, one bucket per day. */
    GUI_HISTORY_RANGE_YEAR,  /**< Last 12 calendar months, one bucket per month. */
    GUI_HISTORY_RANGE_COUNT,
} gui_history_range_t;

/**
 * @brief Counter history callbacks: net counts per time bucket. Called from the LVGL task.
 */
typedef struct {
    /** Add a net change (+1 per count, -1 per correction) to the current buckets of a counter. */
    void (*record)(uint8_t id, int32_t delta);
    /**
     * Copy the buckets of a range up to now, oldest first and the current one last, and the start
     * time of the first one (may be NULL). Returns the number of buckets (at most max).
     */
    size_t (*get)(uint8_t id, gui_history_range_t range, int32_t *out, size_t max, time_t *first_bucket_start);
    void (*clear)(uint8_t id); /**< Erase a counter's history. */
    void (*flush)(void);       /**< Save pending history now; may be NULL. */
} gui_history_service_t;

/**
 * @brief Wall-clock callbacks. Called from the LVGL task.
 *        The GUI reads the time itself with time()/localtime_r().
 */
typedef struct {
    bool (*is_valid)(void);                    /**< Whether the current time is known. */
    bool (*set_local)(const struct tm *local); /**< Set the clock from local time; false on error. */
} gui_clock_service_t;

/**
 * @brief Display hardware callbacks. Called from the LVGL task.
 */
typedef struct {
    void (*set_backlight)(uint8_t percent, uint32_t fade_ms); /**< 0 = off; must not block for the fade. */
    uint8_t dim_percent;                                      /**< Brightness while idle-dimmed; 0 = GUI default. */
} gui_display_service_t;

/**
 * @brief Persistent integer settings by key. Called from the LVGL task.
 *        Without them (NULL), the GUI keeps settings in memory only.
 */
typedef struct {
    int32_t (*get)(const char *key, int32_t def); /**< Return def if the key is not stored. */
    void (*set)(const char *key, int32_t value);  /**< Store immediately. */
} gui_settings_service_t;

/**
 * @brief Device-level actions. Called from the LVGL task.
 */
typedef struct {
    /**
     * Erase all counters and settings, mark the clock as not set and restart, so the device boots
     * like the first time. Does not return on the device.
     */
    void (*factory_reset)(void);
} gui_system_service_t;

/**
 * @brief Everything the GUI needs from the rest of the firmware. Any callback may be NULL.
 */
typedef struct {
    gui_counter_store_t counter_store;
    gui_history_service_t history;
    gui_clock_service_t clock;
    gui_display_service_t display;
    gui_settings_service_t settings;
    gui_system_service_t system;
} gui_services_t;

#ifdef __cplusplus
}
#endif

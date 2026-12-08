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

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Persistence callbacks for the counter values. Called from the LVGL task.
 */
typedef struct {
    bool (*load)(size_t index, int32_t *value); /**< Return false if no value is stored. */
    void (*save)(size_t index, int32_t value);  /**< Called on every change; may be debounced. */
    void (*flush)(void);                        /**< Write pending values now; may be NULL. */
} gui_counter_store_t;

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
 * @brief Everything the GUI needs from the rest of the firmware. Any callback may be NULL.
 */
typedef struct {
    gui_counter_store_t counter_store;
    gui_clock_service_t clock;
    gui_display_service_t display;
    gui_settings_service_t settings;
} gui_services_t;

#ifdef __cplusplus
}
#endif

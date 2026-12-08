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
 * @brief Everything the GUI needs from the rest of the firmware. Any callback may be NULL.
 */
typedef struct {
    gui_counter_store_t counter_store;
    gui_clock_service_t clock;
} gui_services_t;

#ifdef __cplusplus
}
#endif

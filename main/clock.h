/************************************************************
 * @file    clock.h
 * @brief   Wall-clock service: keeps the system time in sync with the RTC (which holds UTC)
 *          and applies the configured time zone, so time()/localtime_r() give local time
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <time.h>
#include "esp_err.h"
#include "rv8263.h"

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
 * @brief Apply CONFIG_CLOCK_TIMEZONE, load the system time from the RTC and start the periodic resync.
 *        If the RTC reports that its oscillator stopped (e.g. the battery was disconnected), the RTC
 *        is reset and the clock stays invalid until clock_set_local() is called.
 * @param rtc Initialized RTC handle that stays valid for the program's lifetime, or NULL if there is
 *            no working RTC (the clock then only lives in RAM until the next reboot).
 * @return ESP_OK, or ESP_ERR_NO_MEM if the resync task could not be created.
 */
esp_err_t clock_init(const rv8263_handle_t *rtc);

/**
 * @brief Whether the current time is known (set by the user and kept by the RTC). Thread-safe.
 */
bool clock_is_valid(void);

/**
 * @brief Set the clock from a local time (interpreted in CONFIG_CLOCK_TIMEZONE, including DST).
 *        Updates the system time and writes UTC to the RTC. Thread-safe.
 * @param local Local date and time; tm_wday, tm_yday and tm_isdst are ignored.
 * @return ESP_OK on success (also when there is no RTC: then only the system time is set),
 *         ESP_ERR_INVALID_ARG if the time is invalid or outside 2000..2099, or an RTC error.
 */
esp_err_t clock_set_local(const struct tm *local);

#ifdef __cplusplus
}
#endif

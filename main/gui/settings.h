/************************************************************
 * @file    settings.h
 * @brief   Settings screen: date and time, display, battery details and the counter list
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Build the settings screen, load it in place of the main screen and move the keypads to
 *        its focus group. Esc on its root page returns (see gui_settings_close()).
 *        Does nothing if it is already open. Call from the LVGL task after gui_init().
 * @param clock Clock service for "Date & time"; must stay valid. NULL treats the system time as valid.
 */
void gui_settings_open(const gui_clock_service_t *clock);

/**
 * @brief Close the settings screen: cancel an open dialog without saving, load the main screen
 *        again, give the keypads back to gui_get_input_group(), rebuild the counter cards and
 *        delete the settings screen. Does nothing if it is not open or if a dialog that must stay
 *        open (see gui_modal_set_keep_open()) is shown.
 *        Must not be called from an event of the settings screen's own widgets.
 */
void gui_settings_close(void);

/**
 * @brief Whether the settings screen is open.
 */
bool gui_settings_is_open(void);

#ifdef __cplusplus
}
#endif

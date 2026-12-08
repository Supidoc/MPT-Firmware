/************************************************************
 * @file    settings_app.h
 * @brief   Settings app: date and time, display, battery details and the counter list
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "gui_services.h"
#include "shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Set the clock service the "Date & time" entry uses. Call before the app is launched.
 * @param clock Clock service; must stay valid. NULL treats the system time as valid.
 */
void gui_settings_init(const gui_clock_service_t *clock);

/**
 * @brief The settings app (GUI_APP_SETTINGS): a list of pages. Keys: Up/Down move, A opens,
 *        Left/Right change option values, B goes back to the list and from the list home.
 */
const gui_app_t *gui_settings_app(void);

#ifdef __cplusplus
}
#endif

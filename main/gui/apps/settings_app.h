/************************************************************
 * @file    settings_app.h
 * @brief   Settings app: date and time, display, battery details, help, intro and factory reset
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
 * @brief Set the services the settings use. Call before the app is launched.
 * @param clock  Clock service for "Date & time"; must stay valid. NULL treats the system time as valid.
 * @param system System service for "Factory reset"; must stay valid. NULL (or a NULL callback)
 *               only shows the intro again.
 */
void gui_settings_init(const gui_clock_service_t *clock, const gui_system_service_t *system);

/**
 * @brief The settings app (GUI_APP_SETTINGS): Date & time, Display, Battery, Help, Show intro and
 *        Factory reset. Keys: Up/Down move, A opens, Left/Right change option values, B goes
 *        back to the list and from the list home.
 */
const gui_app_t *gui_settings_app(void);

#ifdef __cplusplus
}
#endif

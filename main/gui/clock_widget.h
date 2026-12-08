/************************************************************
 * @file    clock_widget.h
 * @brief   Status bar clock ("HH:MM  DD.MM."); Enter opens the set-time dialog
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Create the clock: a flat, focusable button showing local time and date, or "--:--" while
 *        the clock is not valid. The label is redrawn only when the minute changes.
 * @param parent Container to create the widget in (only one clock widget is supported).
 * @param clock  Clock service; must stay valid. NULL treats the system time as valid.
 * @return The button, so the caller can position it and add it to a focus group.
 */
lv_obj_t *gui_clock_widget_create(lv_obj_t *parent, const gui_clock_service_t *clock);

/**
 * @brief Open the set-time dialog, as Enter on the widget does. The clock refreshes after a save.
 * @return true if the dialog was shown.
 */
bool gui_clock_widget_open_set_time(void);

#ifdef __cplusplus
}
#endif

/************************************************************
 * @file    clock_widget.h
 * @brief   Status bar clock ("HH:MM  DD.MM.YYYY"), display only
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
 * @brief Create the clock: a label showing local time and date, or "--:--" while the clock is
 *        not valid. The label is redrawn only when the minute changes.
 * @param parent Container to create the widget in (only one clock widget is supported).
 * @param clock  Clock service; must stay valid. NULL treats the system time as valid.
 * @return The label, so the caller can position it.
 */
lv_obj_t *gui_clock_widget_create(lv_obj_t *parent, const gui_clock_service_t *clock);

/**
 * @brief Redraw the clock now, e.g. after the time was set.
 */
void gui_clock_widget_refresh(void);

#ifdef __cplusplus
}
#endif

/************************************************************
 * @file    status_bar.h
 * @brief   Top status bar: title of the current screen, clock, battery state of charge and charging indicator
 * @author  dg
 * @date    12 Nov 2026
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
 * @brief Create the status bar at the top of parent and a content container filling the rest.
 *        The bar shows a title on the left and the clock, the charging indicator and the battery
 *        on the right. gui_battery_subjects_init() must have been called before. Only one status
 *        bar is supported.
 * @param parent Screen (or container) to build into.
 * @param clock  Clock service for the clock widget; may be NULL (see gui_clock_widget_create()).
 * @return The content container below the status bar, or NULL on error.
 */
lv_obj_t *gui_status_bar_create(lv_obj_t *parent, const gui_clock_service_t *clock);

/**
 * @brief Show a title on the left of the status bar (cut with dots if too long).
 * @param title Text; must stay valid until the next call (not copied). NULL clears the title.
 */
void gui_status_bar_set_title(const char *title);

#ifdef __cplusplus
}
#endif

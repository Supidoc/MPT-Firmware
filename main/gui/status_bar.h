/************************************************************
 * @file    status_bar.h
 * @brief   Top status bar showing the clock, battery state of charge and charging indicator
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
 *        The bar shows the clock on the left and the battery on the right.
 *        gui_battery_subjects_init() must have been called before.
 * @param parent Screen (or container) to build into.
 * @param clock  Clock service for the clock widget; may be NULL (see gui_clock_widget_create()).
 * @param group  Focus group the clock widget is added to; may be NULL.
 * @return The content container below the status bar, or NULL on error.
 */
lv_obj_t *gui_status_bar_create(lv_obj_t *parent, const gui_clock_service_t *clock, lv_group_t *group);

#ifdef __cplusplus
}
#endif

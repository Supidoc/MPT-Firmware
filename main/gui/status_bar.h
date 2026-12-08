/************************************************************
 * @file    status_bar.h
 * @brief   Top status bar: settings button, clock, battery state of charge and charging indicator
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

/**
 * @brief Called when the settings (gear) button is clicked.
 * @param user_data The pointer passed to gui_status_bar_set_settings_cb().
 */
typedef void (*gui_status_bar_settings_cb_t)(void *user_data);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Create the status bar at the top of parent and a content container filling the rest.
 *        The bar shows the settings (gear) button and the clock on the left and the battery on the right.
 *        gui_battery_subjects_init() must have been called before.
 * @param parent Screen (or container) to build into.
 * @param clock  Clock service for the clock widget; may be NULL (see gui_clock_widget_create()).
 * @param group  Focus group the settings button is added to; may be NULL.
 * @return The content container below the status bar, or NULL on error.
 */
lv_obj_t *gui_status_bar_create(lv_obj_t *parent, const gui_clock_service_t *clock, lv_group_t *group);

/**
 * @brief Set what the settings (gear) button does. Without a callback a click is only logged.
 * @param cb        Called on click; NULL removes the callback.
 * @param user_data Passed to cb.
 */
void gui_status_bar_set_settings_cb(gui_status_bar_settings_cb_t cb, void *user_data);

#ifdef __cplusplus
}
#endif

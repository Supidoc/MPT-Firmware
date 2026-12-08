/************************************************************
 * @file    gui.h
 * @brief   Main screen: status bar plus a horizontally scrolling row of counter cards
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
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
 * @brief Build the main screen. Must be called from the LVGL task after LVGL is initialized.
 *        If the clock is not set, the set-time dialog opens right after this call returns
 *        (so keypads attached to gui_get_input_group() in the meantime are redirected to it).
 *        Renders the screen once and then turns the backlight on (see gui_idle_init()).
 * @param services Counter persistence, clock, backlight and settings; must stay valid. NULL (e.g. in
 *                 the live preview) uses an in-memory counter list (3 counters), keeps settings in
 *                 memory and treats the host time as valid.
 */
void gui_init(const gui_services_t *services);

/**
 * @brief Get the focus group holding the screen's interactive widgets.
 *        Attach keypad input devices to it. Valid after gui_init().
 */
lv_group_t *gui_get_input_group(void);

/**
 * @brief Get the counter store the GUI uses: the one from gui_init()'s services, or the in-memory
 *        one if those were NULL. Valid after gui_init().
 */
const gui_counter_store_t *gui_get_counter_store(void);

/**
 * @brief Recreate the counter cards from the store's list, e.g. after counters were added,
 *        renamed or deleted. Focuses the first counter's "+" (or, without counters, the settings
 *        button) and scrolls the row back to the start. Call from the LVGL task after gui_init().
 */
void gui_rebuild_counters(void);

#ifdef __cplusplus
}
#endif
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
 * @brief Recreate the counter cards from the store's list. Call it after every add, rename or
 *        delete (also while another screen is shown), so that the cards always match the list:
 *        counters that stay keep their current value, new ones load theirs from the store.
 *        Focuses the first counter's "+" (or, without counters, the settings button) and scrolls
 *        the row back to the start. Call from the LVGL task after gui_init().
 */
void gui_rebuild_counters(void);

/**
 * @brief Get a counter's current value as the main screen shows it.
 * @param id    Store id of the counter.
 * @param[out] value The value; 0 for a counter without a card and without a stored value.
 * @return false if the counter has no card (not in the list at the last gui_rebuild_counters()).
 */
bool gui_get_counter_value(uint8_t id, int32_t *value);

/**
 * @brief Set a counter's value (e.g. reset it to 0). The card shows it and it is saved to the store.
 * @return false if the counter has no card (see gui_get_counter_value()).
 */
bool gui_set_counter_value(uint8_t id, int32_t value);

#ifdef __cplusplus
}
#endif
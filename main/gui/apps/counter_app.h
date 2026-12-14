/************************************************************
 * @file    counter_app.h
 * @brief   Counter app: a horizontally scrolling row of counter cards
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
#include "gui_services.h"
#include "shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Set up the counter values and load the counter list. Call once from the LVGL task
 *        before the app is launched.
 * @param store   Counter persistence; must stay valid.
 * @param history Counter history (counts recorded, History view); must stay valid. NULL: no history.
 */
void gui_counter_init(const gui_counter_store_t *store, const gui_history_service_t *history);

/**
 * @brief The counter app (GUI_APP_COUNTER). Keys: Left/Right select a card (it is scrolled into
 *        view), Up or A counts the selected counter up, Down counts it down (holding Up/Down
 *        repeats), Start opens the options (History, Rename, Reset, Clear history, Delete, Add
 *        counter), B goes home. Counting is recorded in the history; a reset is not.
 *        History shows the counter's history view (see counter_history_view.h) in place of the
 *        cards; B there returns to the cards.
 */
const gui_app_t *gui_counter_app(void);

/**
 * @brief The counter store passed to gui_counter_init().
 */
const gui_counter_store_t *gui_counter_get_store(void);

/**
 * @brief Re-read the counter list from the store. Call it after every add, rename or delete, so
 *        that values stay attached to the right counters: counters that stay keep their current
 *        value, new ones load theirs from the store. If the app is shown, its cards are recreated.
 */
void gui_counter_reload(void);

/**
 * @brief Get a counter's current value.
 * @param id    Store id of the counter.
 * @param[out] value The value; 0 for a counter not in the list.
 * @return false if the counter is not in the list (as of the last gui_counter_reload()).
 */
bool gui_counter_get_value(uint8_t id, int32_t *value);

/**
 * @brief Set a counter's value (e.g. reset it to 0). It is shown and saved to the store.
 * @return false if the counter is not in the list (see gui_counter_get_value()).
 */
bool gui_counter_set_value(uint8_t id, int32_t value);

/**
 * @brief Index of the selected card (kept while the app is closed).
 */
size_t gui_counter_get_selected(void);

#ifdef __cplusplus
}
#endif

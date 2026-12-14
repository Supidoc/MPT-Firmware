/************************************************************
 * @file    counter_history_view.h
 * @brief   History view of the counter app: a line chart of a counter's value per minute, hour,
 *          day or month, shown in the app's content area
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief B was pressed in the view. Called asynchronously, after the key event: the callback may
 *        delete the view's objects (e.g. clean the content area) and must call
 *        gui_counter_history_close().
 * @param index Index (in the list passed to gui_counter_history_show()) of the counter shown last.
 */
typedef void (*gui_counter_history_back_cb_t)(size_t index);

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Show the history of a counter in an empty content area and set the status bar title.
 *        Keys: Left/Right switch the range (Hour, Day, Week, Month, Year), Up/Down the previous /
 *        next counter, B calls on_back. The chart is refreshed once a minute. The range is kept for
 *        the next time the view is shown.
 * @param content Empty container to build into (the app's content area).
 * @param group   Focus group the view's key receiver is added to (empty).
 * @param history History service; must stay valid.
 * @param list    Counters; must stay valid and unchanged while the view is shown.
 * @param count   Number of counters (> 0).
 * @param index   Counter to show first.
 * @param on_back Called when B is pressed.
 */
void gui_counter_history_show(lv_obj_t *content, lv_group_t *group, const gui_history_service_t *history,
                              const gui_counter_info_t *list, size_t count, size_t index,
                              gui_counter_history_back_cb_t on_back);

/**
 * @brief Release what the view holds outside its objects (timer, async calls) and forget them.
 *        The caller deletes the objects (e.g. by cleaning the content area). Does nothing if the
 *        view is not shown.
 */
void gui_counter_history_close(void);

/**
 * @brief Whether the view is shown.
 */
bool gui_counter_history_is_open(void);

/**
 * @brief Start in the view: offer "Clear history" for the counter shown (after a confirmation).
 */
void gui_counter_history_menu(void);

/**
 * @brief Index of the counter shown (see gui_counter_history_show()).
 */
size_t gui_counter_history_get_index(void);

/**
 * @brief Range shown, or that will be shown next time.
 */
gui_history_range_t gui_counter_history_get_range(void);

#ifdef __cplusplus
}
#endif

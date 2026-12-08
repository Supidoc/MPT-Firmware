/************************************************************
 * @file    option_row.h
 * @brief   Keypad-operated settings row: a label and a value picked from a fixed list of choices
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief One choice of an option row.
 */
typedef struct {
    const char *text; /**< Shown as the row's value; must stay valid while the row exists. */
    int32_t value;    /**< Reported to the change callback. */
} gui_option_t;

/**
 * @brief Called after Left/Right picked another choice.
 * @param value     The new choice's value.
 * @param user_data The pointer passed to gui_option_row_create().
 */
typedef void (*gui_option_changed_cb_t)(int32_t value, void *user_data);

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Create a full-width row "label   < value >" and add it to group. While focused it is
 *        filled with the focus color. Keys: Left/Right pick the previous/next choice (stopping at
 *        the ends), Up/Down move the focus within the group (Prev/Next do so through the keypad).
 *        Other keys (e.g. Esc) are left to further LV_EVENT_KEY handlers of the row.
 * @param parent    Container to create the row in.
 * @param group     Focus group to add the row to; may be NULL.
 * @param label     Row label; must stay valid while the row exists.
 * @param options   Choices in display order; must stay valid while the row exists.
 * @param count     Number of choices, at least 1.
 * @param value     Current value: the choice with the nearest value is selected.
 * @param on_change Called when the choice changes; may be NULL.
 * @param user_data Passed to on_change.
 * @return The row, or NULL if out of memory.
 */
lv_obj_t *gui_option_row_create(lv_obj_t *parent, lv_group_t *group, const char *label,
                                const gui_option_t *options, size_t count, int32_t value,
                                gui_option_changed_cb_t on_change, void *user_data);

/**
 * @brief Get the value of the row's selected choice.
 */
int32_t gui_option_row_get_value(lv_obj_t *row);

/**
 * @brief Index of the choice whose value is nearest to value (the first one on a tie).
 */
size_t gui_option_find_nearest(const gui_option_t *options, size_t count, int32_t value);

#ifdef __cplusplus
}
#endif

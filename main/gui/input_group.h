/************************************************************
 * @file    input_group.h
 * @brief   Helpers for moving the keypad input devices between focus groups
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Iterate over the keypad input devices.
 * @param indev NULL to get the first keypad, otherwise the previous result.
 * @return The next keypad input device, or NULL if there are no more.
 */
lv_indev_t *gui_input_next_keypad(lv_indev_t *indev);

/**
 * @brief Make every keypad input device send its keys to group.
 * @param group Focus group; NULL detaches the keypads from any group.
 */
void gui_input_set_group(lv_group_t *group);

/**
 * @brief Make every keypad whose key is currently pressed ignore that press until it is released,
 *        e.g. after the screen content was replaced, so the release does not click a new widget.
 */
void gui_input_wait_release(void);

#ifdef __cplusplus
}
#endif

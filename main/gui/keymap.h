/************************************************************
 * @file    keymap.h
 * @brief   Drawing of the device's buttons (Game Boy-like layout) for the intro and the help page
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdint.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/* Keys to highlight, combinable */
#define GUI_KEYMAP_DPAD   (1U << 0) /**< D-pad including its center press. */
#define GUI_KEYMAP_A      (1U << 1)
#define GUI_KEYMAP_B      (1U << 2)
#define GUI_KEYMAP_SELECT (1U << 3)
#define GUI_KEYMAP_START  (1U << 4)
#define GUI_KEYMAP_ALL    0x1FU

/** Size of the drawing. */
#define GUI_KEYMAP_WIDTH  184
#define GUI_KEYMAP_HEIGHT 86

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Draw the buttons as they sit on the device: the D-pad on the left, Select and Start in
 *        the middle, B (lower) and A (higher) on the right, each labelled.
 * @param parent    Container to draw into.
 * @param highlight GUI_KEYMAP_* keys drawn in the focus color; the others are grey.
 * @return The drawing (GUI_KEYMAP_WIDTH x GUI_KEYMAP_HEIGHT), to be positioned by the caller.
 */
lv_obj_t *gui_keymap_create(lv_obj_t *parent, uint32_t highlight);

#ifdef __cplusplus
}
#endif

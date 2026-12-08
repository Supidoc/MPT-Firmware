/************************************************************
 * @file    modal.h
 * @brief   Shared plumbing for keypad-operated modal dialogs: a bordered box on the top layer
 *          that receives all keypad input while open and redraws only its own area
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

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/** Opaque modal state. */
typedef struct gui_modal gui_modal_t;

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Create a hidden modal box (an lv_msgbox on the top layer, without the full-screen
 *        backdrop, which is slow to redraw) and its focus group. Fill it, then call gui_modal_show().
 * @param width Box width in pixels.
 * @return The modal, or NULL if another modal is already open or memory ran out.
 */
gui_modal_t *gui_modal_create(int32_t width);

/** @brief The message box to add content and footer buttons to. */
lv_obj_t *gui_modal_get_box(gui_modal_t *modal);

/** @brief The focus group; add every interactive widget of the dialog to it. */
lv_group_t *gui_modal_get_group(gui_modal_t *modal);

/**
 * @brief Lay out, center and reveal the box (so only its final area is redrawn), focus a widget,
 *        and redirect every keypad input device to the dialog.
 * @param modal Modal from gui_modal_create().
 * @param focus Widget to focus first; may be NULL.
 */
void gui_modal_show(gui_modal_t *modal, lv_obj_t *focus);

/**
 * @brief Give the keypads back to their previous groups, delete the box and free the modal.
 *        Safe to call from an event of one of the box's own widgets. The previously focused widget
 *        behind the dialog keeps its focus.
 */
void gui_modal_close(gui_modal_t *modal);

#ifdef __cplusplus
}
#endif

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
#include <stdbool.h>
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Maximum number of footer buttons added with gui_modal_add_button(). */
#define GUI_MODAL_MAX_BUTTONS 8

/*
 * Keys in every dialog:
 *   A (LV_KEY_ENTER)  on a field (gui_modal_add_field()): the primary action; on a footer button:
 *                     that button's action. A never moves the focus.
 *   B (LV_KEY_ESC)    cancel (gui_modal_set_cancel_cb(), else close).
 *   D-pad             moves within the content (handled by the field itself) and between the
 *                     footer buttons (any direction moves to the previous / next button).
 */

/***************************
 *     Public Typedefs     *
 ***************************/

/** Opaque modal state. */
typedef struct gui_modal gui_modal_t;

/**
 * @brief Closes the dialog without applying anything, as its B key (LV_KEY_ESC) does.
 * @param user_data The pointer passed to gui_modal_set_cancel_cb().
 */
typedef void (*gui_modal_cancel_cb_t)(void *user_data);

/**
 * @brief A dialog action: the primary action (Save, Yes) or a footer button's action.
 * @param user_data The pointer passed with the callback.
 */
typedef void (*gui_modal_action_cb_t)(void *user_data);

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
 * @brief Add a content widget (e.g. a value field) to the dialog's focus group. A (its CLICKED
 *        event) runs the primary action and B cancels; the widget handles the D-pad itself.
 */
void gui_modal_add_field(gui_modal_t *modal, lv_obj_t *field);

/**
 * @brief Add a footer button to the box and the focus group. A runs cb, B cancels, the D-pad
 *        moves to the previous / next widget of the group.
 * @param modal     Modal from gui_modal_create().
 * @param text      Button text; copied.
 * @param cb        Called on A; may be NULL.
 * @param user_data Passed to cb.
 * @return The button, or NULL if GUI_MODAL_MAX_BUTTONS buttons exist already.
 */
lv_obj_t *gui_modal_add_button(gui_modal_t *modal, const char *text, gui_modal_action_cb_t cb, void *user_data);

/**
 * @brief Set the primary action (Save, Yes) that A runs on any field (gui_modal_add_field()).
 * @param modal     Modal from gui_modal_create().
 * @param cb        The action; NULL: A does nothing on fields.
 * @param user_data Passed to cb.
 */
void gui_modal_set_primary_cb(gui_modal_t *modal, gui_modal_action_cb_t cb, void *user_data);

/**
 * @brief Set how the dialog is cancelled: by B, and from outside, e.g. when the screen turns off
 *        (see gui_modal_cancel_open()). The callback must close the modal with gui_modal_close().
 * @param modal     Modal from gui_modal_create().
 * @param cb        Cancel callback; NULL makes B and gui_modal_cancel_open() close the modal directly.
 * @param user_data Passed to cb.
 */
void gui_modal_set_cancel_cb(gui_modal_t *modal, gui_modal_cancel_cb_t cb, void *user_data);

/**
 * @brief Keep the dialog open when gui_modal_cancel_open() is called, e.g. a dialog the device
 *        cannot work without.
 */
void gui_modal_set_keep_open(gui_modal_t *modal, bool keep_open);

/** @brief Whether a modal is currently open. */
bool gui_modal_is_open(void);

/**
 * @brief Cancel the open modal through its cancel callback, unless it was marked with
 *        gui_modal_set_keep_open(). Must not be called from an event of the modal's own widgets.
 * @return true if no modal is open afterwards, false if one was kept open.
 */
bool gui_modal_cancel_open(void);

/**
 * @brief Give the keypads back to their previous groups, delete the box and free the modal.
 *        Safe to call from an event of one of the box's own widgets. The previously focused widget
 *        behind the dialog keeps its focus.
 */
void gui_modal_close(gui_modal_t *modal);

#ifdef __cplusplus
}
#endif

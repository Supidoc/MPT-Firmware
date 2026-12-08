/************************************************************
 * @file    text_input_dialog.h
 * @brief   Modal dialog for entering a short text with the keypad (character wheel)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Longest text the dialog can edit, in characters. */
#define GUI_TEXT_INPUT_MAX_LEN GUI_COUNTER_NAME_MAX

/** Characters Up/Down cycle through, in order. */
#define GUI_TEXT_INPUT_CHARSET " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.#"

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Called with the entered text after Save closed the dialog.
 * @param text      Entered text without trailing spaces, never empty; only valid during the call.
 * @param user_data The pointer passed to gui_text_input_show().
 */
typedef void (*gui_text_input_done_cb_t)(const char *text, void *user_data);

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Show the text input dialog: a title, one cell per character and Cancel / Save.
 *        Keys in the cells: Up/Down change the character at the cursor (holding repeats),
 *        Left/Right move the cursor (past the first or last cell to the buttons), A saves, B cancels.
 *        Save refuses an empty text (it then reads "Name?"); trailing spaces are removed.
 *        gui_modal_cancel_open() closes it like Cancel. Must be called from the LVGL task.
 * @param title     Text above the cells; copied by the dialog.
 * @param initial   Text to start with; may be NULL. Cut to max_len; characters outside
 *                  GUI_TEXT_INPUT_CHARSET are kept until changed.
 * @param max_len   Number of cells, 1..GUI_TEXT_INPUT_MAX_LEN (larger values are clamped).
 * @param on_done   Called after Save; may be NULL.
 * @param user_data Passed to on_done.
 * @return true if the dialog was shown, false if another dialog is already open or memory ran out.
 */
bool gui_text_input_show(const char *title, const char *initial, size_t max_len,
                         gui_text_input_done_cb_t on_done, void *user_data);

#ifdef __cplusplus
}
#endif

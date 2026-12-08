/************************************************************
 * @file    confirm_dialog.h
 * @brief   Modal Cancel/Yes confirmation dialog operated with the keypad
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Called when the user confirms the dialog.
 * @param user_data The pointer passed to gui_confirm_dialog_show().
 */
typedef void (*gui_confirm_cb_t)(void *user_data);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Show a modal dialog with the given question and "Cancel" / "Yes" buttons.
 *        While open, all keypad input devices are redirected to the dialog. "Cancel" is focused
 *        first, as the question usually guards a destructive action. The D-pad moves between the
 *        buttons, A activates the focused one; B or "Cancel" closes it; "Yes" calls on_confirm and
 *        closes it. gui_modal_cancel_open() closes it like "Cancel". Must be called from the LVGL task.
 * @param text       Question to show; copied by the dialog.
 * @param on_confirm Called when "Yes" is chosen; may be NULL.
 * @param user_data  Passed to on_confirm.
 * @return true if the dialog was shown, false if another dialog is already open or memory ran out.
 */
bool gui_confirm_dialog_show(const char *text, gui_confirm_cb_t on_confirm, void *user_data);

#ifdef __cplusplus
}
#endif

/************************************************************
 * @file    action_dialog.h
 * @brief   Modal dialog offering a few actions as buttons, plus Cancel, operated with the keypad
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Maximum number of actions, not counting Cancel. */
#define GUI_ACTION_DIALOG_MAX_ACTIONS 6

/** Buttons (with Cancel) that are shown in one row; more wrap into a second row. */
#define GUI_ACTION_DIALOG_ROW_MAX 5

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Called after an action was chosen and the dialog is closed. Another dialog can only be
 *        opened once the closed one is gone: defer it with lv_async_call().
 * @param index     Index of the chosen action in the array passed to gui_action_dialog_show().
 * @param user_data The pointer passed to gui_action_dialog_show().
 */
typedef void (*gui_action_cb_t)(size_t index, void *user_data);

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Show a modal dialog with a title and one button per action followed by "Cancel".
 *        More than GUI_ACTION_DIALOG_ROW_MAX buttons wrap into a second row. The first action is
 *        focused. The D-pad moves between the buttons, A chooses the focused
 *        one; B, "Cancel" and gui_modal_cancel_open() close it without calling on_action.
 *        Must be called from the LVGL task.
 * @param title     Text above the buttons; copied by the dialog.
 * @param actions   Button labels; must stay valid while the dialog is open.
 * @param count     Number of actions, 1..GUI_ACTION_DIALOG_MAX_ACTIONS.
 * @param on_action Called with the chosen action; may be NULL.
 * @param user_data Passed to on_action.
 * @return true if the dialog was shown, false if another dialog is already open, count is out of
 *         range or memory ran out.
 */
bool gui_action_dialog_show(const char *title, const char *const *actions, size_t count,
                            gui_action_cb_t on_action, void *user_data);

#ifdef __cplusplus
}
#endif

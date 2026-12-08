/************************************************************
 * @file    set_time_dialog.h
 * @brief   Modal dialog for setting the local date and time with the keypad
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Called after the new time was saved.
 * @param user_data The pointer passed to gui_set_time_dialog_show().
 */
typedef void (*gui_set_time_saved_cb_t)(void *user_data);

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Show the set-time dialog: fields for hour, minute, day, month and year plus Cancel / Save.
 *        Starts with the current local time, or 2026-01-01 00:00 if the clock is not valid.
 *        Keys: Up/Down change the focused field, Left/Right move between fields and buttons,
 *        A saves from any field, B cancels. Must be called from the LVGL task.
 * @param clock     Clock service used to check validity and to save; must stay valid. NULL (or a NULL
 *                  set_local) only closes the dialog on Save.
 * @param on_saved  Called after a successful save; may be NULL.
 * @param user_data Passed to on_saved.
 * @param keep_open true: stay open when gui_modal_cancel_open() is called (e.g. on screen off), for
 *                  the dialog that asks for the time because the clock is not set. false: such a
 *                  call closes it without saving.
 * @return true if the dialog was shown, false if another dialog is already open or memory ran out.
 */
bool gui_set_time_dialog_show(const gui_clock_service_t *clock, gui_set_time_saved_cb_t on_saved, void *user_data, bool keep_open);

#ifdef __cplusplus
}
#endif

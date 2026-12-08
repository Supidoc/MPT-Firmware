/************************************************************
 * @file    gui_keys.h
 * @brief   Key codes of the global keys that the GUI handles itself before LVGL sees them
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/*
 * Key scheme (Game Boy-like layout):
 *   D-pad          LV_KEY_UP / LV_KEY_DOWN / LV_KEY_LEFT / LV_KEY_RIGHT: move, change values
 *   D-pad center   LV_KEY_ENTER, like A
 *   A              LV_KEY_ENTER: confirm / open / primary action
 *   B              LV_KEY_ESC: back / cancel; held for GUI_KEY_HOME_HOLD_MS: home
 *   Select         GUI_KEY_HOME: home (app launcher)
 *   Start          GUI_KEY_MENU: options menu of the current screen
 *
 * GUI_KEY_HOME and GUI_KEY_MENU are values LVGL does not interpret (LV_KEY_PREV / LV_KEY_NEXT would
 * move the focus). gui_shell_filter_key() handles them and never passes them on to LVGL.
 */

/** Select: go to the home screen. */
#define GUI_KEY_HOME 0xE000U

/** Start: open the options menu of the current screen. */
#define GUI_KEY_MENU 0xE001U

/** Holding B (LV_KEY_ESC) this long goes to the home screen instead of back. */
#define GUI_KEY_HOME_HOLD_MS 1000U

#ifdef __cplusplus
}
#endif

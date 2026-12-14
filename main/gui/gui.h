/************************************************************
 * @file    gui.h
 * @brief   GUI entry point: builds the app shell, registers the apps and runs the boot sequence
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Build the GUI. Must be called from the LVGL task after LVGL is initialized.
 *        Boot order: the intro on the first boot (until GUI_SETTING_INTRO_DONE is stored), then,
 *        if the clock is not set, the set-time dialog over the last used app (the counter app
 *        the first time). Without the intro the dialog opens right after this call returns (so
 *        keypads attached to gui_get_input_group() in the meantime are redirected to it).
 *        Renders the screen once and then turns the backlight on (see gui_idle_init()).
 *        Attach the keypad with gui_shell_filter_key() as its key filter.
 * @param services Counter persistence, clock, backlight and settings; must stay valid. NULL (e.g. in
 *                 the live preview) uses an in-memory counter list (3 counters), keeps settings in
 *                 memory (and skips the intro) and treats the host time as valid.
 */
void gui_init(const gui_services_t *services);

/**
 * @brief Get the focus group the keypad input devices must be attached to (the shell's app group).
 *        Valid after gui_init().
 */
lv_group_t *gui_get_input_group(void);

#ifdef __cplusplus
}
#endif

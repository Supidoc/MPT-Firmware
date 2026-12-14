/************************************************************
 * @file    intro.h
 * @brief   First-boot introduction: three pages that teach the buttons
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdint.h>
#include "shell.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Settings key: 1 once the intro was shown (finished or left). */
#define GUI_SETTING_INTRO_DONE "intro_done"

/** Number of intro pages. */
#define GUI_INTRO_PAGE_COUNT 3

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief The intro app (GUI_APP_INTRO, not in the launcher). Pages: welcome with the button
 *        drawing; D-pad / A / B; Select / Start. A (and Right) go forward, B (and Left) go back;
 *        A on the last page and B on the first page leave it for the return app (see
 *        gui_intro_show()). Leaving it in any way, also with Select or a held B (home), stores
 *        GUI_SETTING_INTRO_DONE.
 */
const gui_app_t *gui_intro_app(void);

/**
 * @brief Launch the intro (deferred, see gui_shell_launch()).
 * @param return_app App to launch when the intro is finished or left with B.
 */
void gui_intro_show(uint8_t return_app);

/**
 * @brief Set the app the intro returns to, for launching it with gui_shell_launch_now() at boot.
 */
void gui_intro_set_return_app(uint8_t return_app);

/**
 * @brief Current page (0..GUI_INTRO_PAGE_COUNT - 1) while the intro is shown.
 */
uint8_t gui_intro_get_page(void);

#ifdef __cplusplus
}
#endif

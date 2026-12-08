/************************************************************
 * @file    shell.h
 * @brief   App shell: status bar, the app content area, the app registry, app switching and the
 *          global keys (Select = home, Start = options, hold B = home)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/* Stable app ids: the last used one is stored (GUI_SETTING_LAST_APP), so never renumber them */
#define GUI_APP_HOME     0 /**< App launcher. */
#define GUI_APP_COUNTER  1
#define GUI_APP_SETTINGS 2
#define GUI_APP_INTRO    3 /**< First-boot introduction. */

/** Maximum number of registered apps. */
#define GUI_SHELL_MAX_APPS 8

/** Settings key (gui_settings_service_t) of the last used launcher app. */
#define GUI_SETTING_LAST_APP "last_app"

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief An app: it fills the content area below the status bar while it is the current app.
 *        Only one app exists at a time: it is created on launch and destroyed when another one is
 *        launched. All callbacks run in the LVGL task.
 */
typedef struct {
    uint8_t id;         /**< One of the GUI_APP_* ids. */
    const char *name;   /**< Status bar title and launcher label; must stay valid. */
    const char *icon;   /**< Launcher icon text (e.g. an LV_SYMBOL_*); must stay valid. */
    bool in_launcher;   /**< Shown in the launcher and remembered as the last used app. */
    /**
     * Build the app into content (428 x GUI_CONTENT_HEIGHT, empty) and add its focusable widgets to
     * group (empty). The app handles B (LV_KEY_ESC) itself; on its top level it calls gui_shell_home().
     */
    void (*create)(lv_obj_t *content, lv_group_t *group);
    /**
     * Release everything that is not a child of content (timers, async calls, pointers); the shell
     * then deletes content's children. May be NULL.
     */
    void (*destroy)(void);
    /** Start was pressed and no dialog is open: show the options menu. NULL: Start does nothing. */
    void (*on_menu)(void);
} gui_app_t;

/**
 * @brief Called after an app was launched.
 * @param id Id of the app that is now shown.
 */
typedef void (*gui_shell_app_changed_cb_t)(uint8_t id);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Build the status bar and the content area on the active screen and create the focus group
 *        the apps use. Call once from the LVGL task, after gui_battery_subjects_init().
 * @param clock    Clock service for the status bar clock; may be NULL.
 * @param settings Settings persistence for the last used app and gui_shell_get_setting(); may be
 *                 NULL (or have NULL callbacks): values are then kept in memory only.
 */
void gui_shell_init(const gui_clock_service_t *clock, const gui_settings_service_t *settings);

/**
 * @brief Register an app. The launcher shows the in_launcher apps in registration order.
 * @param app App description; must stay valid.
 * @return false if the table is full, the id is taken or app/create is NULL.
 */
bool gui_shell_register_app(const gui_app_t *app);

/**
 * @brief Get a registered app by position (registration order).
 * @return The app, or NULL if index is past the end.
 */
const gui_app_t *gui_shell_get_app(size_t index);

/**
 * @brief Find a registered app by id.
 * @return The app, or NULL if no app has that id.
 */
const gui_app_t *gui_shell_find_app(uint8_t id);

/**
 * @brief Launch an app once the current event is processed (safe to call from an event of the
 *        current app's own widgets). An open dialog is cancelled first; a dialog that must stay open
 *        (gui_modal_set_keep_open()) keeps the current app. Launching the current app does nothing.
 *        An in_launcher app is stored as the last used app.
 */
void gui_shell_launch(uint8_t id);

/**
 * @brief Launch an app right away, like gui_shell_launch(). Must not be called from an event of
 *        the current app's widgets. Used at boot.
 * @return true if the app is shown afterwards.
 */
bool gui_shell_launch_now(uint8_t id);

/**
 * @brief Select / hold B: cancel an open dialog (unless it must stay open) and go to the launcher.
 */
void gui_shell_home(void);

/**
 * @brief Start: open the current app's options menu, unless a dialog is open.
 */
void gui_shell_menu(void);

/**
 * @brief Id of the app currently shown, or GUI_SHELL_NO_APP before the first launch.
 */
uint8_t gui_shell_get_current_app(void);

/**
 * @brief Id of the app shown before the current one, or GUI_SHELL_NO_APP.
 */
uint8_t gui_shell_get_previous_app(void);

/** Returned by gui_shell_get_current_app() / gui_shell_get_previous_app() when there is none. */
#define GUI_SHELL_NO_APP 0xFF

/**
 * @brief Id of the stored last used launcher app, or fallback if none (or an unknown one) is stored.
 */
uint8_t gui_shell_get_last_app(uint8_t fallback);

/**
 * @brief Set the status bar title, e.g. for an app's sub-page. Launching an app sets its name.
 * @param title Text; must stay valid until the next title change (not copied).
 */
void gui_shell_set_title(const char *title);

/**
 * @brief The focus group of the current app. Keypads are attached to it (and given back to it
 *        after a dialog). Valid after gui_shell_init().
 */
lv_group_t *gui_shell_get_group(void);

/**
 * @brief Set a callback that runs after every app launch (one callback; NULL removes it).
 */
void gui_shell_set_app_changed_cb(gui_shell_app_changed_cb_t cb);

/**
 * @brief Read an integer setting through the settings service, or from memory without one.
 */
int32_t gui_shell_get_setting(const char *key, int32_t def);

/**
 * @brief Store an integer setting through the settings service, or in memory without one.
 */
void gui_shell_set_setting(const char *key, int32_t value);

/**
 * @brief The keypad filter (input_key_filter_t): turns the raw button state, read every keypad
 *        period, into what LVGL sees. Call from the LVGL task.
 *        - A new press that wakes the screen (gui_idle_filter_key()) is swallowed until all buttons
 *          are released.
 *        - GUI_KEY_HOME (Select) runs gui_shell_home(), GUI_KEY_MENU (Start) gui_shell_menu(), on
 *          press; LVGL never sees them.
 *        - LV_KEY_ESC (B) acts on release: a press shorter than GUI_KEY_HOME_HOLD_MS is reported
 *          to LVGL as a press and an immediate release once B is let go; holding it that long runs
 *          gui_shell_home() instead, and LVGL never sees that press.
 *        - Every other key is reported as it is (LVGL repeats held arrow keys).
 * @param key  Pressed key (0 = none), as input_get_pressed_key() reports it.
 * @param data Keypad read data to fill.
 */
void gui_shell_filter_key(uint32_t key, lv_indev_data_t *data);

#ifdef __cplusplus
}
#endif

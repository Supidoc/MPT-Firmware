/************************************************************
 * @file    idle.h
 * @brief   Backlight brightness and idle handling: dims, then turns the screen off when no key
 *          is pressed for a while, and wakes it on the next key (which is swallowed)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

#pragma once

/********************
 *     Includes    *
 ********************/
#include <stdbool.h>
#include <stdint.h>
#include "lvgl.h"
#include "gui_services.h"

#ifdef __cplusplus
extern "C" {
#endif

/***********************************
 *     Public Macros / Defines     *
 ***********************************/

/** Settings keys (gui_settings_service_t) used by the idle handling. */
#define GUI_SETTING_BRIGHTNESS "brightness" /**< Normal brightness in percent. */
#define GUI_SETTING_DIM_S      "dim_s"      /**< Idle seconds until dimmed; 0 = never. */
#define GUI_SETTING_OFF_S      "off_s"      /**< Idle seconds until off; 0 = never. */

#define GUI_IDLE_BRIGHTNESS_MIN     10
#define GUI_IDLE_BRIGHTNESS_MAX     100
#define GUI_IDLE_BRIGHTNESS_DEFAULT 80
#define GUI_IDLE_DIM_S_DEFAULT      30
#define GUI_IDLE_OFF_S_DEFAULT      120
/** Upper limit for both timeouts (one day). */
#define GUI_IDLE_TIMEOUT_MAX_S      86400

/** Number of hooks gui_idle_add_sleep_hook() can hold. */
#define GUI_IDLE_MAX_SLEEP_HOOKS 4

/***************************
 *     Public Typedefs     *
 ***************************/

/**
 * @brief Screen state.
 */
typedef enum {
    GUI_IDLE_STATE_NORMAL, /**< Backlight at the configured brightness. */
    GUI_IDLE_STATE_DIMMED, /**< Backlight at the dim level after dim_s idle seconds. */
    GUI_IDLE_STATE_OFF,    /**< Backlight off after off_s idle seconds. */
} gui_idle_state_t;

/**
 * @brief User-adjustable idle settings.
 */
typedef struct {
    uint8_t brightness; /**< GUI_IDLE_BRIGHTNESS_MIN..GUI_IDLE_BRIGHTNESS_MAX percent. */
    uint32_t dim_s;     /**< Idle seconds until dimmed; 0 = never. Ignored if not below a non-zero off_s. */
    uint32_t off_s;     /**< Idle seconds until off; 0 = never. */
} gui_idle_config_t;

/**
 * @brief Called when the screen turns off, e.g. to close dialogs and return to the main screen.
 */
typedef void (*gui_idle_sleep_hook_t)(void *user_data);

/****************************
 *     Public Variables     *
 ****************************/

/**************************************
 *     Public Function Prototypes    *
 **************************************/

/**
 * @brief Load the settings, render the current screen once and turn the backlight on at the
 *        configured brightness, then start watching for inactivity. Call from the LVGL task after
 *        the screen is built and gui_battery_subjects_init() has run. Only call once.
 * @param display  Backlight control; must stay valid. NULL or NULL callbacks: nothing is driven.
 * @param settings Settings persistence; must stay valid. NULL or NULL callbacks: in-memory defaults.
 */
void gui_idle_init(const gui_display_service_t *display, const gui_settings_service_t *settings);

/**
 * @brief Ask whether a new key press should be swallowed. Call on every new key press, before
 *        reporting it to LVGL. Counts as activity; if the screen was dimmed or off, it is woken.
 * @return true if the screen was dimmed or off: the key only woke it and must not be reported.
 */
bool gui_idle_filter_key(void);

/**
 * @brief Register a hook that is called every time the screen turns off.
 * @return false if all GUI_IDLE_MAX_SLEEP_HOOKS slots are taken or hook is NULL.
 */
bool gui_idle_add_sleep_hook(gui_idle_sleep_hook_t hook, void *user_data);

/**
 * @brief Re-read the settings from the settings service and apply them. A brightness change takes
 *        effect at once in the normal state. Without a settings service this only re-applies.
 */
void gui_idle_apply_settings(void);

/**
 * @brief Get the settings currently in effect.
 */
void gui_idle_get_config(gui_idle_config_t *config);

/**
 * @brief Change the settings: values are clamped, changed ones stored through the settings service
 *        (or kept in memory without one) and applied as gui_idle_apply_settings() does.
 */
void gui_idle_set_config(const gui_idle_config_t *config);

/**
 * @brief Get the current screen state.
 */
gui_idle_state_t gui_idle_get_state(void);

#ifdef __cplusplus
}
#endif

/************************************************************
 * @file    shell.c
 * @brief   App shell: status bar, the app content area, the app registry, app switching and the
 *          global keys (Select = home, Start = options, hold B = home)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "shell.h"
#include <string.h>
#include "gui_keys.h"
#include "gui_theme.h"
#include "idle.h"
#include "input_group.h"
#include "modal.h"
#include "status_bar.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/

/** Number of settings kept in memory when there is no settings service. */
#define GUI_SHELL_MEMORY_SETTINGS 4

/***************************
 *     Private Typedefs     *
 ***************************/

/** What the keypad filter does with the keys until all buttons are released. */
typedef enum {
    GUI_KEYS_PASS,    /**< Report the keys to LVGL. */
    GUI_KEYS_SWALLOW, /**< The press was used up (woke the screen, global key): report nothing. */
    GUI_KEYS_B_HELD,  /**< B is held: back on release, home after GUI_KEY_HOME_HOLD_MS. */
} gui_keys_mode_t;

/**
 * @brief An integer setting kept in memory.
 */
typedef struct {
    const char *key; /**< NULL for a free entry. */
    int32_t value;
} gui_shell_memory_setting_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_shell_launch_async_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_settings_service_t *s_settings = NULL;
static gui_shell_memory_setting_t s_memory_settings[GUI_SHELL_MEMORY_SETTINGS];
static const gui_app_t *s_apps[GUI_SHELL_MAX_APPS];
static size_t s_app_count = 0;
static const gui_app_t *s_current = NULL;
static uint8_t s_previous_id = GUI_SHELL_NO_APP;
static lv_obj_t *s_content = NULL;
static lv_group_t *s_group = NULL;
static gui_shell_app_changed_cb_t s_app_changed_cb = NULL;
static bool s_launch_pending = false;
static uint8_t s_launch_id = GUI_SHELL_NO_APP;

/* Keypad filter state */
static uint32_t s_prev_key = 0;              /**< Raw key at the previous read. */
static gui_keys_mode_t s_keys_mode = GUI_KEYS_PASS;
static uint32_t s_b_pressed_tick = 0;        /**< When B was pressed (GUI_KEYS_B_HELD). */
static bool s_esc_release_pending = false;   /**< A short B press was reported; report its release next. */

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_shell_init(const gui_clock_service_t *clock, const gui_settings_service_t *settings)
{
    s_settings = settings;

    s_group = lv_group_create();
    lv_group_set_wrap(s_group, true);

    s_content = gui_status_bar_create(lv_screen_active(), clock);
    if (s_content == NULL) {
        return;
    }
    lv_obj_set_style_bg_color(s_content, lv_color_hex(GUI_COLOR_CONTENT_BG), 0);
    lv_obj_set_style_bg_opa(s_content, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(s_content, 0, 0);
    lv_obj_set_scrollable(s_content, false);
}

bool gui_shell_register_app(const gui_app_t *app)
{
    if (app == NULL || app->create == NULL || s_app_count >= GUI_SHELL_MAX_APPS ||
            gui_shell_find_app(app->id) != NULL) {
        return false;
    }
    s_apps[s_app_count++] = app;
    return true;
}

const gui_app_t *gui_shell_get_app(size_t index)
{
    return index < s_app_count ? s_apps[index] : NULL;
}

const gui_app_t *gui_shell_find_app(uint8_t id)
{
    for (size_t i = 0; i < s_app_count; i++) {
        if (s_apps[i]->id == id) {
            return s_apps[i];
        }
    }
    return NULL;
}

void gui_shell_launch(uint8_t id)
{
    s_launch_id = id;
    if (!s_launch_pending) {
        s_launch_pending = true;
        lv_async_call(gui_shell_launch_async_cb, NULL);
    }
}

bool gui_shell_launch_now(uint8_t id)
{
    const gui_app_t *app = gui_shell_find_app(id);
    if (app == NULL || s_content == NULL) {
        return false;
    }

    // A dialog keeps the group of the app behind it to restore, so it must not outlive the app
    if (!gui_modal_cancel_open()) {
        return false;
    }
    if (app == s_current) {
        return true;
    }

    if (s_current != NULL) {
        if (s_current->destroy != NULL) {
            s_current->destroy();
        }
        s_previous_id = s_current->id;
    }

    // Emptying the group first keeps the deletion from moving the focus through every widget
    lv_group_remove_all_objs(s_group);
    lv_obj_clean(s_content);
    s_current = app;

    // A key still held must not act on the new app's widgets when it is released
    gui_input_set_group(s_group);
    gui_input_wait_release();

    gui_status_bar_set_title(app->name);
    app->create(s_content, s_group);

    if (app->in_launcher && gui_shell_get_setting(GUI_SETTING_LAST_APP, -1) != app->id) {
        gui_shell_set_setting(GUI_SETTING_LAST_APP, app->id);
    }
    if (s_app_changed_cb != NULL) {
        s_app_changed_cb(app->id);
    }
    return true;
}

void gui_shell_home(void)
{
    // Cancelled right away, so that a dialog that must stay open keeps the keys
    if (!gui_modal_cancel_open()) {
        return;
    }
    gui_shell_launch(GUI_APP_HOME);
}

void gui_shell_menu(void)
{
    if (gui_modal_is_open() || s_current == NULL || s_current->on_menu == NULL) {
        return;
    }
    s_current->on_menu();
}

uint8_t gui_shell_get_current_app(void)
{
    return s_current != NULL ? s_current->id : GUI_SHELL_NO_APP;
}

uint8_t gui_shell_get_previous_app(void)
{
    return s_previous_id;
}

uint8_t gui_shell_get_last_app(uint8_t fallback)
{
    int32_t id = gui_shell_get_setting(GUI_SETTING_LAST_APP, -1);
    if (id < 0 || id > UINT8_MAX) {
        return fallback;
    }

    const gui_app_t *app = gui_shell_find_app((uint8_t)id);
    return app != NULL && app->in_launcher ? app->id : fallback;
}

void gui_shell_set_title(const char *title)
{
    gui_status_bar_set_title(title);
}

lv_group_t *gui_shell_get_group(void)
{
    return s_group;
}

void gui_shell_set_app_changed_cb(gui_shell_app_changed_cb_t cb)
{
    s_app_changed_cb = cb;
}

int32_t gui_shell_get_setting(const char *key, int32_t def)
{
    if (s_settings != NULL && s_settings->get != NULL) {
        return s_settings->get(key, def);
    }

    for (size_t i = 0; i < GUI_SHELL_MEMORY_SETTINGS; i++) {
        if (s_memory_settings[i].key != NULL && strcmp(s_memory_settings[i].key, key) == 0) {
            return s_memory_settings[i].value;
        }
    }
    return def;
}

void gui_shell_set_setting(const char *key, int32_t value)
{
    if (s_settings != NULL && s_settings->set != NULL) {
        s_settings->set(key, value);
        return;
    }

    gui_shell_memory_setting_t *free_entry = NULL;
    for (size_t i = 0; i < GUI_SHELL_MEMORY_SETTINGS; i++) {
        if (s_memory_settings[i].key == NULL) {
            if (free_entry == NULL) {
                free_entry = &s_memory_settings[i];
            }
        } else if (strcmp(s_memory_settings[i].key, key) == 0) {
            s_memory_settings[i].value = value;
            return;
        }
    }
    if (free_entry != NULL) {
        *free_entry = (gui_shell_memory_setting_t) {
            .key = key, .value = value
        };
    }
}

void gui_shell_filter_key(uint32_t key, lv_indev_data_t *data)
{
    data->continue_reading = false;

    // Second half of a short B press: released right after the press, in the same read cycle
    if (s_esc_release_pending) {
        s_esc_release_pending = false;
        data->key = LV_KEY_ESC;
        data->state = LV_INDEV_STATE_RELEASED;
        return;
    }

    bool pressed = key != 0;
    bool new_press = pressed && s_prev_key == 0;
    s_prev_key = key;

    if (new_press) {
        if (gui_idle_filter_key()) {
            s_keys_mode = GUI_KEYS_SWALLOW;
        } else if (key == GUI_KEY_HOME) {
            s_keys_mode = GUI_KEYS_SWALLOW;
            gui_shell_home();
        } else if (key == GUI_KEY_MENU) {
            s_keys_mode = GUI_KEYS_SWALLOW;
            gui_shell_menu();
        } else if (key == LV_KEY_ESC) {
            s_keys_mode = GUI_KEYS_B_HELD;
            s_b_pressed_tick = lv_tick_get();
        } else {
            s_keys_mode = GUI_KEYS_PASS;
        }
    } else if (!pressed) {
        if (s_keys_mode == GUI_KEYS_B_HELD) {
            // Short B: back. Reported now, released in the next read, which LVGL does right away.
            s_keys_mode = GUI_KEYS_PASS;
            s_esc_release_pending = true;
            data->key = LV_KEY_ESC;
            data->state = LV_INDEV_STATE_PRESSED;
            data->continue_reading = true;
            return;
        }
        s_keys_mode = GUI_KEYS_PASS;
    } else if (s_keys_mode == GUI_KEYS_B_HELD && lv_tick_elaps(s_b_pressed_tick) >= GUI_KEY_HOME_HOLD_MS) {
        s_keys_mode = GUI_KEYS_SWALLOW;
        gui_shell_home();
    }

    // Select / Start pressed while another key was still held: not for LVGL either
    if (s_keys_mode != GUI_KEYS_PASS || key == GUI_KEY_HOME || key == GUI_KEY_MENU) {
        data->state = LV_INDEV_STATE_RELEASED; // data->key keeps the last reported key
        return;
    }
    if (pressed) {
        data->key = key;
    }
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

static void gui_shell_launch_async_cb(void *user_data)
{
    (void)user_data;

    if (!s_launch_pending) {
        return;
    }
    s_launch_pending = false;
    gui_shell_launch_now(s_launch_id);
}

/************************************************************
 * @file    idle.c
 * @brief   Backlight brightness and idle handling: dims, then turns the screen off when no key
 *          is pressed for a while, and wakes it on the next key (which is swallowed)
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "idle.h"
#include <stddef.h>
#include "battery_subjects.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_IDLE_POLL_PERIOD_MS 250
#define GUI_IDLE_DIM_FADE_MS    500
#define GUI_IDLE_OFF_FADE_MS    500
#define GUI_IDLE_WAKE_FADE_MS   150
#define GUI_IDLE_MS_PER_S       1000U

/** Dim level if the display service does not provide one. */
#define GUI_IDLE_DIM_PERCENT_DEFAULT 10

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief A registered sleep hook.
 */
typedef struct {
    gui_idle_sleep_hook_t hook;
    void *user_data;
} gui_idle_hook_slot_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_idle_load_config(void);
static void gui_idle_clamp_config(gui_idle_config_t *config);
static gui_idle_state_t gui_idle_target_state(uint32_t inactive_ms);
static void gui_idle_update(void);
static void gui_idle_enter(gui_idle_state_t state, uint32_t fade_ms);
static void gui_idle_set_backlight(uint8_t percent, uint32_t fade_ms);
static uint8_t gui_idle_dim_percent(void);
static void gui_idle_trigger_activity(void);
static void gui_idle_timer_cb(lv_timer_t *timer);
static void gui_idle_charging_changed_cb(lv_observer_t *observer, lv_subject_t *subject);

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_display_service_t *s_display = NULL;
static const gui_settings_service_t *s_settings = NULL;
static gui_idle_config_t s_config = {
    .brightness = GUI_IDLE_BRIGHTNESS_DEFAULT,
    .dim_s = GUI_IDLE_DIM_S_DEFAULT,
    .off_s = GUI_IDLE_OFF_S_DEFAULT,
};
static gui_idle_state_t s_state = GUI_IDLE_STATE_NORMAL;
static gui_idle_hook_slot_t s_hooks[GUI_IDLE_MAX_SLEEP_HOOKS];
static int32_t s_last_charging = -1; /**< -1 until the observer has seen the first value. */
static bool s_initialized = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_idle_init(const gui_display_service_t *display, const gui_settings_service_t *settings)
{
    s_display = display;
    s_settings = settings;
    gui_idle_load_config();

    s_state = GUI_IDLE_STATE_NORMAL;
    gui_idle_trigger_activity();

    // Draw the first frame before the backlight comes on, so no stale frame memory is shown
    lv_refr_now(NULL);
    gui_idle_set_backlight(s_config.brightness, GUI_IDLE_WAKE_FADE_MS);

    lv_subject_add_observer(gui_battery_subjects()->is_charging, gui_idle_charging_changed_cb, NULL);
    lv_timer_create(gui_idle_timer_cb, GUI_IDLE_POLL_PERIOD_MS, NULL);

    s_initialized = true;
}

bool gui_idle_filter_key(void)
{
    if (!s_initialized) {
        return false;
    }

    gui_idle_trigger_activity();
    if (s_state == GUI_IDLE_STATE_NORMAL) {
        return false;
    }

    gui_idle_enter(GUI_IDLE_STATE_NORMAL, GUI_IDLE_WAKE_FADE_MS);
    return true;
}

bool gui_idle_add_sleep_hook(gui_idle_sleep_hook_t hook, void *user_data)
{
    if (hook == NULL) {
        return false;
    }

    for (size_t i = 0; i < GUI_IDLE_MAX_SLEEP_HOOKS; i++) {
        if (s_hooks[i].hook == NULL) {
            s_hooks[i] = (gui_idle_hook_slot_t) {
                .hook = hook, .user_data = user_data
            };
            return true;
        }
    }

    return false;
}

void gui_idle_apply_settings(void)
{
    gui_idle_load_config();

    // Re-apply the level of the current state, then re-evaluate it against the new timeouts
    if (s_state == GUI_IDLE_STATE_NORMAL) {
        gui_idle_set_backlight(s_config.brightness, GUI_IDLE_WAKE_FADE_MS);
    } else if (s_state == GUI_IDLE_STATE_DIMMED) {
        gui_idle_set_backlight(gui_idle_dim_percent(), GUI_IDLE_WAKE_FADE_MS);
    }
    if (s_initialized) {
        gui_idle_update();
    }
}

void gui_idle_get_config(gui_idle_config_t *config)
{
    if (config != NULL) {
        *config = s_config;
    }
}

void gui_idle_set_config(const gui_idle_config_t *config)
{
    if (config == NULL) {
        return;
    }

    gui_idle_config_t next = *config;
    gui_idle_clamp_config(&next);

    if (s_settings != NULL && s_settings->set != NULL) {
        if (next.brightness != s_config.brightness) {
            s_settings->set(GUI_SETTING_BRIGHTNESS, next.brightness);
        }
        if (next.dim_s != s_config.dim_s) {
            s_settings->set(GUI_SETTING_DIM_S, (int32_t)next.dim_s);
        }
        if (next.off_s != s_config.off_s) {
            s_settings->set(GUI_SETTING_OFF_S, (int32_t)next.off_s);
        }
    }

    // Kept in memory as well, so it also works without a (readable) settings service
    s_config = next;
    gui_idle_apply_settings();
}

gui_idle_state_t gui_idle_get_state(void)
{
    return s_state;
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Read the settings from the settings service into s_config; keep s_config without one.
 */
static void gui_idle_load_config(void)
{
    if (s_settings != NULL && s_settings->get != NULL) {
        int32_t brightness = s_settings->get(GUI_SETTING_BRIGHTNESS, s_config.brightness);
        int32_t dim_s = s_settings->get(GUI_SETTING_DIM_S, (int32_t)s_config.dim_s);
        int32_t off_s = s_settings->get(GUI_SETTING_OFF_S, (int32_t)s_config.off_s);

        s_config.brightness = (uint8_t)LV_CLAMP(GUI_IDLE_BRIGHTNESS_MIN, brightness, GUI_IDLE_BRIGHTNESS_MAX);
        s_config.dim_s = (uint32_t)LV_CLAMP(0, dim_s, GUI_IDLE_TIMEOUT_MAX_S);
        s_config.off_s = (uint32_t)LV_CLAMP(0, off_s, GUI_IDLE_TIMEOUT_MAX_S);
    }

    gui_idle_clamp_config(&s_config);
}

static void gui_idle_clamp_config(gui_idle_config_t *config)
{
    config->brightness = LV_CLAMP(GUI_IDLE_BRIGHTNESS_MIN, config->brightness, GUI_IDLE_BRIGHTNESS_MAX);
    config->dim_s = LV_MIN(config->dim_s, GUI_IDLE_TIMEOUT_MAX_S);
    config->off_s = LV_MIN(config->off_s, GUI_IDLE_TIMEOUT_MAX_S);
}

/**
 * @brief State the screen should be in after inactive_ms without activity.
 *        Dimming is skipped if it would not come before a configured screen-off.
 */
static gui_idle_state_t gui_idle_target_state(uint32_t inactive_ms)
{
    uint32_t inactive_s = inactive_ms / GUI_IDLE_MS_PER_S;
    bool off_enabled = s_config.off_s > 0;
    bool dim_enabled = s_config.dim_s > 0 && (!off_enabled || s_config.dim_s < s_config.off_s);

    if (off_enabled && inactive_s >= s_config.off_s) {
        return GUI_IDLE_STATE_OFF;
    }
    if (dim_enabled && inactive_s >= s_config.dim_s) {
        return GUI_IDLE_STATE_DIMMED;
    }
    return GUI_IDLE_STATE_NORMAL;
}

/**
 * @brief Move to the state matching the current inactive time.
 */
static void gui_idle_update(void)
{
    gui_idle_state_t target = gui_idle_target_state(lv_display_get_inactive_time(NULL));
    if (target == s_state) {
        return;
    }

    uint32_t fade_ms = GUI_IDLE_WAKE_FADE_MS;
    if (target == GUI_IDLE_STATE_DIMMED) {
        fade_ms = GUI_IDLE_DIM_FADE_MS;
    } else if (target == GUI_IDLE_STATE_OFF) {
        fade_ms = GUI_IDLE_OFF_FADE_MS;
    }
    gui_idle_enter(target, fade_ms);
}

/**
 * @brief Switch to a state: set its backlight level and, when turning off, run the sleep hooks.
 */
static void gui_idle_enter(gui_idle_state_t state, uint32_t fade_ms)
{
    s_state = state;

    switch (state) {
    case GUI_IDLE_STATE_NORMAL:
        gui_idle_set_backlight(s_config.brightness, fade_ms);
        break;
    case GUI_IDLE_STATE_DIMMED:
        gui_idle_set_backlight(gui_idle_dim_percent(), fade_ms);
        break;
    case GUI_IDLE_STATE_OFF:
        gui_idle_set_backlight(0, fade_ms);
        for (size_t i = 0; i < GUI_IDLE_MAX_SLEEP_HOOKS; i++) {
            if (s_hooks[i].hook != NULL) {
                s_hooks[i].hook(s_hooks[i].user_data);
            }
        }
        break;
    }
}

static void gui_idle_set_backlight(uint8_t percent, uint32_t fade_ms)
{
    if (s_display != NULL && s_display->set_backlight != NULL) {
        s_display->set_backlight(percent, fade_ms);
    }
}

/**
 * @brief Dim level, never brighter than the normal brightness.
 */
static uint8_t gui_idle_dim_percent(void)
{
    uint8_t dim = GUI_IDLE_DIM_PERCENT_DEFAULT;
    if (s_display != NULL && s_display->dim_percent > 0) {
        dim = s_display->dim_percent;
    }
    return LV_MIN(dim, s_config.brightness);
}

static void gui_idle_trigger_activity(void)
{
    lv_display_t *display = lv_display_get_default();
    if (display != NULL) {
        lv_display_trigger_activity(display);
    }
}

static void gui_idle_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    gui_idle_update();
}

/**
 * @brief Plugging in or unplugging the charger counts as activity: it wakes the screen.
 *        The observer is also called once when added; that call only records the value.
 */
static void gui_idle_charging_changed_cb(lv_observer_t *observer, lv_subject_t *subject)
{
    (void)observer;

    int32_t charging = lv_subject_get_int(subject);
    bool changed = s_last_charging >= 0 && charging != s_last_charging;
    s_last_charging = charging;

    if (changed) {
        gui_idle_trigger_activity();
        gui_idle_update();
    }
}

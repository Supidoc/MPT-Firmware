/************************************************************
 * @file    gui.c
 * @brief   GUI entry point: builds the app shell, registers the apps and runs the boot sequence
 * @author  dg
 * @date    02 Oct 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "gui.h"
#include "battery_subjects.h"
#include "clock_widget.h"
#include "counter_app.h"
#include "fake_counter_store.h"
#include "fake_history.h"
#include "home.h"
#include "intro.h"
#include "idle.h"
#include "modal.h"
#include "set_time_dialog.h"
#include "settings_app.h"
#include "shell.h"

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_ask_for_time_cb(void *user_data);
static void gui_time_saved_cb(void *user_data);
static void gui_sleep_cb(void *user_data);
static void gui_app_changed_cb(uint8_t id);
#ifdef LVGL_LIVE_PREVIEW
void lvgl_live_preview_init(void);
#endif

/*****************************
 *     Private Variables     *
 *****************************/
static const gui_clock_service_t *s_clock = NULL;
static const gui_history_service_t *s_history = NULL;
static bool s_ask_for_time = false; /**< The clock is not set: ask once the first real app is shown. */

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_init(const gui_services_t *services)
{
    s_clock = services != NULL ? &services->clock : NULL;
    const gui_settings_service_t *settings = services != NULL ? &services->settings : NULL;

    gui_battery_subjects_init();
    gui_shell_init(s_clock, settings);

    s_history = services != NULL ? &services->history : gui_fake_history();
    gui_counter_init(services != NULL ? &services->counter_store : gui_fake_counter_store(), s_history);
    gui_settings_init(s_clock, services != NULL ? &services->system : NULL);

    // Registration order is the launcher's tile order
    gui_shell_register_app(gui_home_app());
    gui_shell_register_app(gui_counter_app());
    gui_shell_register_app(gui_settings_app());
    gui_shell_register_app(gui_intro_app());

    gui_idle_add_sleep_hook(gui_sleep_cb, NULL);
    gui_shell_set_app_changed_cb(gui_app_changed_cb);

    // Boot order: intro (first boot only) -> set-time dialog (clock not set) -> last used app.
    // The dialog opens over the app once the intro is gone (see gui_app_changed_cb()).
    // Without a settings service (live preview) nothing remembers the intro, so it is skipped.
    s_ask_for_time = s_clock != NULL && s_clock->is_valid != NULL && !s_clock->is_valid();
    uint8_t last_app = gui_shell_get_last_app(GUI_APP_COUNTER);
    bool show_intro = settings != NULL && settings->get != NULL && gui_shell_get_setting(GUI_SETTING_INTRO_DONE, 0) == 0;
    if (show_intro) {
        gui_intro_set_return_app(last_app);
        gui_shell_launch_now(GUI_APP_INTRO);
    } else {
        gui_shell_launch_now(last_app);
    }

    // Last: renders the finished screen once, then turns the backlight on
    gui_idle_init(services != NULL ? &services->display : NULL, settings);
}

lv_group_t *gui_get_input_group(void)
{
    return gui_shell_get_group();
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief The first app after the intro is shown: ask for the time if the clock is not set.
 *        Deferred, so that at boot the keypads (attached to the input group after gui_init()
 *        returns) get redirected to the dialog.
 */
static void gui_app_changed_cb(uint8_t id)
{
    if (s_ask_for_time && id != GUI_APP_INTRO) {
        s_ask_for_time = false;
        lv_async_call(gui_ask_for_time_cb, NULL);
    }
}

static void gui_ask_for_time_cb(void *user_data)
{
    (void)user_data;
    // Stays open when the screen turns off: the device needs the time
    gui_set_time_dialog_show(s_clock, gui_time_saved_cb, NULL, true);
}

static void gui_time_saved_cb(void *user_data)
{
    (void)user_data;
    gui_clock_widget_refresh();
}

/**
 * @brief Screen turned off: close dialogs without saving and save the counter history. The current
 *        app stays open. A dialog that must stay open (the clock is not set) keeps everything as it is.
 */
static void gui_sleep_cb(void *user_data)
{
    (void)user_data;
    gui_modal_cancel_open();
    if (s_history->flush != NULL) {
        s_history->flush();
    }
}

#ifdef LVGL_LIVE_PREVIEW
// gives the live preview tool a way to initialize your UI
void lvgl_live_preview_init(void)
{
    gui_init(NULL);
}
#endif

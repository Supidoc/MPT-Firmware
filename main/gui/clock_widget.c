/************************************************************
 * @file    clock_widget.c
 * @brief   Status bar clock ("HH:MM  DD.MM."); Enter opens the set-time dialog
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "clock_widget.h"
#include <time.h>
#include "gui_theme.h"
#include "set_time_dialog.h"

/************************************
 *     Private Macros / Defines    *
 ************************************/
#define GUI_CLOCK_POLL_PERIOD_MS 1000
#define GUI_CLOCK_SECONDS_PER_MINUTE 60

/***************************
 *     Private Typedefs     *
 ***************************/

/**
 * @brief State of the clock widget.
 */
typedef struct {
    const gui_clock_service_t *clock;
    lv_obj_t *label;
    time_t shown_minute; /**< Minute (time / 60) currently shown; -1 forces a redraw. */
    bool shown_valid;
} gui_clock_widget_t;

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static void gui_clock_refresh(bool force);
static void gui_clock_timer_cb(lv_timer_t *timer);
static void gui_clock_clicked_cb(lv_event_t *e);
static void gui_clock_saved_cb(void *user_data);

/*****************************
 *     Private Variables     *
 *****************************/
static gui_clock_widget_t s_widget;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

lv_obj_t *gui_clock_widget_create(lv_obj_t *parent, const gui_clock_service_t *clock)
{
    s_widget = (gui_clock_widget_t) {
        .clock = clock,
        .shown_minute = -1,
    };

    // Flat button: looks like plain status bar text, shows a border only when focused
    lv_obj_t *btn = lv_button_create(parent);
    lv_obj_set_size(btn, GUI_CLOCK_WIDGET_WIDTH, GUI_STATUS_BAR_HEIGHT);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_border_width(btn, GUI_DIALOG_BORDER_WIDTH, LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(GUI_COLOR_FOCUS), LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY); // the border marks focus; an outline would be clipped
    lv_obj_set_style_pad_hor(btn, GUI_CLOCK_WIDGET_PAD_HOR, 0);
    lv_obj_set_style_text_color(btn, lv_obj_get_style_text_color(parent, LV_PART_MAIN), 0);
    lv_obj_add_event_cb(btn, gui_clock_clicked_cb, LV_EVENT_CLICKED, NULL);

    s_widget.label = lv_label_create(btn);
    lv_obj_align(s_widget.label, LV_ALIGN_LEFT_MID, 0, 0);
    gui_clock_refresh(true);

    lv_timer_create(gui_clock_timer_cb, GUI_CLOCK_POLL_PERIOD_MS, NULL);
    return btn;
}

bool gui_clock_widget_open_set_time(void)
{
    return gui_set_time_dialog_show(s_widget.clock, gui_clock_saved_cb, NULL);
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Update the label if the minute or the validity changed (or always if force).
 */
static void gui_clock_refresh(bool force)
{
    if (s_widget.label == NULL) {
        return;
    }

    const gui_clock_service_t *clock = s_widget.clock;
    bool valid = clock == NULL || clock->is_valid == NULL || clock->is_valid();
    time_t now = time(NULL);
    time_t minute = now / GUI_CLOCK_SECONDS_PER_MINUTE;

    if (!force && valid == s_widget.shown_valid && minute == s_widget.shown_minute) {
        return;
    }
    s_widget.shown_valid = valid;
    s_widget.shown_minute = minute;

    if (!valid) {
        lv_label_set_text_static(s_widget.label, "--:--");
        return;
    }

    struct tm local;
    localtime_r(&now, &local);
    lv_label_set_text_fmt(s_widget.label, "%02d:%02d  %02d.%02d.", local.tm_hour, local.tm_min, local.tm_mday,
                          local.tm_mon + 1);
}

static void gui_clock_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    gui_clock_refresh(false);
}

static void gui_clock_clicked_cb(lv_event_t *e)
{
    (void)e;
    gui_clock_widget_open_set_time();
}

static void gui_clock_saved_cb(void *user_data)
{
    (void)user_data;
    gui_clock_refresh(true);
}

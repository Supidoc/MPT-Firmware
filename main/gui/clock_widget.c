/************************************************************
 * @file    clock_widget.c
 * @brief   Status bar clock ("HH:MM  DD.MM.YYYY"), display only
 * @author  dg
 * @date    08 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "clock_widget.h"
#include <time.h>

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

    s_widget.label = lv_label_create(parent);
    gui_clock_refresh(true);

    lv_timer_create(gui_clock_timer_cb, GUI_CLOCK_POLL_PERIOD_MS, NULL);
    return s_widget.label;
}

void gui_clock_widget_refresh(void)
{
    gui_clock_refresh(true);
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
    lv_label_set_text_fmt(s_widget.label, "%02d:%02d  %02d.%02d.%04d", local.tm_hour, local.tm_min, local.tm_mday,
                          local.tm_mon + 1, local.tm_year + 1900);
}

static void gui_clock_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    gui_clock_refresh(false);
}

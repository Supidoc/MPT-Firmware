/************************************************************
 * @file    battery_subjects.c
 * @brief   LVGL subjects that mirror the battery service for the GUI
 * @author  dg
 * @date    07 Dec 2026
 ************************************************************/

/********************
 *     Includes    *
 ********************/
#include "battery_subjects.h"
#ifndef LVGL_LIVE_PREVIEW
#include "sdkconfig.h"
#include "battery.h"
#endif

/************************************
 *     Private Macros / Defines    *
 ************************************/

/** Offset between 0.1 K and 0.1 degrees Celsius. */
#define GUI_BATTERY_ZERO_CELSIUS_DK 2732

/***************************
 *     Private Typedefs     *
 ***************************/

/*****************************************
 *     Private Function Declarations     *
 *****************************************/
static lv_subject_t *gui_battery_subject_create(void);
#ifndef LVGL_LIVE_PREVIEW
static void gui_battery_subjects_refresh_cb(lv_timer_t *timer);
#endif

/****************************
 *     Public Variables     *
 ****************************/

/*****************************
 *     Private Variables     *
 *****************************/
static gui_battery_subjects_t s_subjects;
static bool s_initialized = false;

/*******************************************
 *     Public Function Implementations     *
 *******************************************/

void gui_battery_subjects_init(void)
{
    if (s_initialized) {
        return;
    }

    s_subjects.voltage_mv = gui_battery_subject_create();
    s_subjects.average_current_ma = gui_battery_subject_create();
    s_subjects.state_of_charge_percent = gui_battery_subject_create();
    lv_subject_set_min_value_int(s_subjects.state_of_charge_percent, 0);
    lv_subject_set_max_value_int(s_subjects.state_of_charge_percent, 100);
    s_subjects.remaining_capacity_mah = gui_battery_subject_create();
    s_subjects.full_charge_capacity_mah = gui_battery_subject_create();
    s_subjects.time_to_empty_minutes = gui_battery_subject_create();
    s_subjects.time_to_full_minutes = gui_battery_subject_create();
    s_subjects.time_to_empty_valid = gui_battery_subject_create();
    s_subjects.time_to_full_valid = gui_battery_subject_create();
    s_subjects.is_charging = gui_battery_subject_create();

#ifdef LVGL_LIVE_PREVIEW
    // Plausible values so the preview shows a populated status bar
    lv_subject_set_int(s_subjects.state_of_charge_percent, 75);
    lv_subject_set_int(s_subjects.is_charging, 1);
#else
    lv_timer_t *timer = lv_timer_create(gui_battery_subjects_refresh_cb, CONFIG_BATTERY_REFRESH_PERIOD_MS, NULL);
    lv_timer_ready(timer); // pick up a measurement as soon as one is available
#endif

    s_initialized = true;
}

gui_battery_subjects_t *gui_battery_subjects(void)
{
    return &s_subjects;
}

bool gui_battery_get_details(gui_battery_details_t *details)
{
    if (details == NULL) {
        return false;
    }

#ifdef LVGL_LIVE_PREVIEW
    *details = (gui_battery_details_t) {
        .voltage_mv = 3987,
        .current_ma = 412,
        .power_mw = 1642,
        .temperature_dc = 236,
        .state_of_charge_percent = 75,
        .state_of_health_percent = 97,
        .remaining_capacity_mah = 1520,
        .full_charge_capacity_mah = 2031,
        .time_to_full_minutes = 74,
        .power_valid = true,
        .temperature_valid = true,
        .state_of_health_valid = true,
        .time_to_full_valid = true,
        .is_charging = true,
    };
    return true;
#else
    battery_measurements_t m;
    if (battery_get_measurements(&m) != ESP_OK) {
        return false;
    }

    *details = (gui_battery_details_t) {
        .voltage_mv = m.voltage_mv,
        .current_ma = m.average_current_ma,
        .power_mw = m.average_power_mw,
        .temperature_dc = (int32_t)m.temperature_dk - GUI_BATTERY_ZERO_CELSIUS_DK,
        .state_of_charge_percent = m.state_of_charge_percent,
        .state_of_health_percent = m.state_of_health_percent,
        .remaining_capacity_mah = m.remaining_capacity_mah,
        .full_charge_capacity_mah = m.full_charge_capacity_mah,
        .time_to_empty_minutes = m.estimated_time_to_empty_minutes,
        .time_to_full_minutes = m.estimated_time_to_full_minutes,
        .power_valid = m.average_power_valid,
        .temperature_valid = m.temperature_valid,
        .state_of_health_valid = m.state_of_health_valid,
        .time_to_empty_valid = m.estimated_time_to_empty_valid,
        .time_to_full_valid = m.estimated_time_to_full_valid,
        .is_charging = m.is_charging,
    };
    return true;
#endif
}

/********************************************
 *     Private Function Implementations     *
 ********************************************/

/**
 * @brief Create an integer subject with value 0.
 */
static lv_subject_t *gui_battery_subject_create(void)
{
    lv_subject_t *subject = lv_subject_create(LV_SUBJECT_TYPE_INT);
    LV_ASSERT_MALLOC(subject);
    return subject;
}

#ifndef LVGL_LIVE_PREVIEW
/**
 * @brief Copy the latest battery measurements into the subjects.
 *        Runs in the LVGL task, so updating subjects here is safe.
 */
static void gui_battery_subjects_refresh_cb(lv_timer_t *timer)
{
    (void)timer;

    battery_measurements_t m;
    if (battery_get_measurements(&m) != ESP_OK) {
        return;
    }

    lv_subject_set_int(s_subjects.voltage_mv, m.voltage_mv);
    lv_subject_set_int(s_subjects.average_current_ma, m.average_current_ma);
    lv_subject_set_int(s_subjects.state_of_charge_percent, m.state_of_charge_percent);
    lv_subject_set_int(s_subjects.remaining_capacity_mah, m.remaining_capacity_mah);
    lv_subject_set_int(s_subjects.full_charge_capacity_mah, m.full_charge_capacity_mah);
    lv_subject_set_int(s_subjects.time_to_empty_minutes, m.estimated_time_to_empty_minutes);
    lv_subject_set_int(s_subjects.time_to_full_minutes, m.estimated_time_to_full_minutes);
    lv_subject_set_int(s_subjects.time_to_empty_valid, m.estimated_time_to_empty_valid);
    lv_subject_set_int(s_subjects.time_to_full_valid, m.estimated_time_to_full_valid);
    lv_subject_set_int(s_subjects.is_charging, m.is_charging);
}
#endif
